// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CoopParisGrowthLink.h"

#include "RTS_Survival/Game/Coop/Paris/CoopParisEngine.h"

#include "Engine/ActorChannel.h"
#include "Engine/NetConnection.h"
#include "Engine/NetDriver.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathGrowthSubsystem.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

DEFINE_LOG_CATEGORY_STATIC(LogCoopParisGrowth, Log, All);

namespace CoopParisGrowthLinkPrivate
{
	constexpr int64 StateIntervalMs = 25 * CoopParis::MsPerSecond;
	// The guest's match may start listening a moment after its connection is up.
	constexpr int64 RepeatMs = 3 * CoopParis::MsPerSecond;
	constexpr int32 Repeats = 3;
	// About seven megabytes; a longer state can only be a damaged packet.
	constexpr int32 MaxStateParts = 8192;
	constexpr int32 MaxKeptRows = 4096;
}

FCoopParisGrowthLink::~FCoopParisGrowthLink()
{
	if (UPurpleDeathGrowthSubsystem* const Growth = M_Growth.Get())
	{
		Growth->OnHostEvent.Remove(M_RowHandle);
	}
	if (ACoopParisStatus* const Status = M_Status.Get())
	{
		Status->OnGrowthPacket.Remove(M_PacketHandle);
	}
}

void FCoopParisGrowthLink::Start(UPurpleDeathGrowthSubsystem& Growth, ACoopParisStatus& Status)
{
	if (M_Growth.IsValid())
	{
		return;
	}
	M_Growth = &Growth;
	M_Status = &Status;
	if (Status.HasAuthority())
	{
		M_RowHandle = Growth.OnHostEvent.AddRaw(this, &FCoopParisGrowthLink::OnHostRow);
		return;
	}
	ApplyRow = [Target = M_Growth](const TConstArrayView<uint8> Row)
	{
		return Target.IsValid() && Target->ApplyHostEvent(Row);
	};
	ApplyState = [Target = M_Growth](const TConstArrayView<uint8> State)
	{
		return Target.IsValid() && Target->ApplyState(State);
	};
	M_PacketHandle = Status.OnGrowthPacket.AddRaw(this, &FCoopParisGrowthLink::Receive);
}

// -------------------------------------------------------------------------------------------------------------- Host

void FCoopParisGrowthLink::OnHostRow(const TConstArrayView<uint8> Row)
{
	++M_HostSequence;
	if (not bM_IsGuestThere)
	{
		// The state for the next connection holds this row.
		return;
	}
	if (not M_Outbox.AddRow(Row, M_HostSequence))
	{
		// The guest is too far behind: it notices the missing rows, and a fresh state is shorter than all of them.
		M_Outbox.Clear();
		M_NextStateAt = 0;
		M_RepeatsLeft = FMath::Max(M_RepeatsLeft, 1);
	}
}

void FCoopParisGrowthLink::StepHost(const int64 Now, const uint32 Generation, const bool bIsGuestThere)
{
	if (bM_IsGuestThere != bIsGuestThere || M_KnownGeneration != Generation)
	{
		bM_IsGuestThere = bIsGuestThere;
		M_KnownGeneration = Generation;
		M_Outbox.Clear();
		M_NextStateAt = 0;
		M_RepeatsLeft = CoopParisGrowthLinkPrivate::Repeats;
	}
	if (not bM_IsGuestThere)
	{
		return;
	}
	// A state that is still on its way must not be followed by a copy that only holds up the rows.
	if (Now >= M_NextStateAt && not M_Outbox.GetHasState())
	{
		QueueState(Now);
	}
	SendWaiting(Now);
}

void FCoopParisGrowthLink::QueueState(const int64 Now)
{
	const UPurpleDeathGrowthSubsystem* const Growth = M_Growth.Get();
	if (not IsValid(Growth))
	{
		return;
	}
	const bool bIsForNewGuest = M_RepeatsLeft > 0;
	M_RepeatsLeft = FMath::Max(0, M_RepeatsLeft - 1);
	M_NextStateAt = Now + (M_RepeatsLeft > 0
		? CoopParisGrowthLinkPrivate::RepeatMs : CoopParisGrowthLinkPrivate::StateIntervalMs);
	TArray<uint8> State;
	const double StartedAt = FPlatformTime::Seconds();
	Growth->CaptureState(State);
	constexpr double ToMilliseconds = 1000.0;
	UE_LOG(LogCoopParisGrowth, Verbose, TEXT("RTS_PARIS growth_state bytes=%d ms=%.2f"), State.Num(),
	       (FPlatformTime::Seconds() - StartedAt) * ToMilliseconds);
	if (State.IsEmpty() && not bIsForNewGuest)
	{
		return;
	}
	if (State.Num() > CoopParisGrowthLinkPrivate::MaxStateParts * FCoopParisGrowthOutbox::PacketBytes)
	{
		RTSFunctionLibrary::ReportError(TEXT("Coop Paris: the state of the growth is too big for the guest."));
		return;
	}
	M_Outbox.AddState(State, M_HostSequence);
}

void FCoopParisGrowthLink::SendWaiting(const int64 Now)
{
	if (M_Outbox.GetWaiting() == 0)
	{
		return;
	}
	const TOptional<int32> UnderWay = GetPacketsUnderWay();
	ACoopParisStatus* const Status = M_Status.Get();
	if (not UnderWay.IsSet() || not IsValid(Status))
	{
		return;
	}
	for (int32 Left = M_Outbox.GetAllowed(Now, UnderWay.GetValue()); Left > 0; --Left)
	{
		Status->SendGrowth(M_Outbox.Take());
	}
}

TOptional<int32> FCoopParisGrowthLink::GetPacketsUnderWay() const
{
	ACoopParisStatus* const Status = M_Status.Get();
	const UNetDriver* const Driver = IsValid(Status) && Status->GetWorld() ? Status->GetWorld()->GetNetDriver() : nullptr;
	if (not Driver)
	{
		return {};
	}
	TOptional<int32> Most;
	for (UNetConnection* const Connection : Driver->ClientConnections)
	{
		const UActorChannel* const Channel = IsValid(Connection)
			? Connection->FindActorChannelRef(TWeakObjectPtr<AActor>(Status)) : nullptr;
		if (Channel && Connection->IsNetReady(false))
		{
			Most = FMath::Max(Most.Get(0), Channel->NumOutRec);
		}
	}
	return Most;
}

TArray<FCoopParisGrowthPacket> FCoopParisGrowthLink::Split(const TConstArrayView<uint8> State, const uint32 Sequence)
{
	constexpr int32 PacketBytes = FCoopParisGrowthOutbox::PacketBytes;
	const int32 Count = FMath::Max(1, FMath::DivideAndRoundUp(State.Num(), PacketBytes));
	TArray<FCoopParisGrowthPacket> Packets;
	Packets.Reserve(Count);
	for (int32 Index = 0; Index < Count; ++Index)
	{
		FCoopParisGrowthPacket& Packet = Packets.AddDefaulted_GetRef();
		Packet.Sequence = Sequence;
		Packet.Part = static_cast<uint16>(Index);
		Packet.PartCount = static_cast<uint16>(Count);
		const int32 Start = Index * PacketBytes;
		Packet.Bytes = State.Slice(Start, FMath::Min(PacketBytes, State.Num() - Start));
	}
	return Packets;
}

// ------------------------------------------------------------------------------------------------------------- Guest

void FCoopParisGrowthLink::Receive(const FCoopParisGrowthPacket& Packet)
{
	if (Packet.Bytes.Num() > FCoopParisGrowthOutbox::MaxPacketBytes)
	{
		return;
	}
	if (Packet.PartCount == 0)
	{
		ReceiveRowPart(Packet);
		return;
	}
	ReceiveStatePart(Packet);
}

void FCoopParisGrowthLink::ReceiveStatePart(const FCoopParisGrowthPacket& Packet)
{
	const bool bIsPossible = Packet.Part < Packet.PartCount
		&& Packet.PartCount <= CoopParisGrowthLinkPrivate::MaxStateParts;
	if (not bIsPossible)
	{
		return;
	}
	if (not bM_NeedsState && Packet.Sequence > M_GuestSequence)
	{
		// Every row before this state has been sent, so the last ones got lost and no later row shows it.
		AskForState();
	}
	if (not bM_NeedsState)
	{
		return;
	}
	const bool bIsSameState = M_StatePartCount == Packet.PartCount && M_StateSequence == Packet.Sequence;
	const bool bIsKnownPart = bIsSameState && M_StateParts.IsValidIndex(Packet.Part);
	if (bIsKnownPart && M_StateParts[Packet.Part] == Packet.Bytes)
	{
		return;
	}
	if (Packet.Part == 0)
	{
		// Two states can carry the same number when no row came between them; their parts must not be mixed.
		M_StateParts.Reset();
		M_StateSequence = Packet.Sequence;
		M_StatePartCount = Packet.PartCount;
	}
	else if (not bIsSameState || Packet.Part != M_StateParts.Num())
	{
		// Parts come in order, so one is missing: the next state starts again at its first part.
		M_StateParts.Reset();
		M_StatePartCount = 0;
		return;
	}
	M_StateParts.Add(Packet.Bytes);
	if (M_StateParts.Num() == M_StatePartCount)
	{
		FinishState();
	}
}

void FCoopParisGrowthLink::FinishState()
{
	TArray<uint8> State;
	for (const TArray<uint8>& Part : M_StateParts)
	{
		State.Append(Part);
	}
	M_StateParts.Reset();
	M_StatePartCount = 0;
	if (not ApplyState || not ApplyState(State))
	{
		return;
	}
	bM_NeedsState = false;
	M_GuestSequence = M_StateSequence;
	// A row that does not follow puts itself and the later ones back.
	TArray<FRow> Rows = MoveTemp(M_KeptRows);
	M_KeptRows.Reset();
	for (FRow& Row : Rows)
	{
		ReceiveRow(MoveTemp(Row));
	}
}

void FCoopParisGrowthLink::ReceiveRowPart(const FCoopParisGrowthPacket& Packet)
{
	constexpr uint16 First = FCoopParisGrowthOutbox::FirstOfRow;
	constexpr uint16 Piece = FCoopParisGrowthOutbox::PieceOfRow;
	if ((Packet.Part & Piece) == 0)
	{
		M_OpenRowPartsLeft = 0;
		ReceiveRow({Packet.Sequence, Packet.Bytes});
		return;
	}
	const int32 PartsLeft = Packet.Part & ~(First | Piece);
	const bool bIsOpenRow = M_OpenRowPartsLeft > 0 && M_OpenRow.Sequence == Packet.Sequence;
	if (bIsOpenRow && PartsLeft >= M_OpenRowPartsLeft)
	{
		// This piece has been here before.
		return;
	}
	if ((Packet.Part & First) != 0)
	{
		M_OpenRow = {Packet.Sequence, Packet.Bytes};
		M_OpenRowPartsLeft = PartsLeft;
		return;
	}
	if (not bIsOpenRow || PartsLeft != M_OpenRowPartsLeft - 1)
	{
		// A piece is missing. This row never arrives, so the next one shows the gap.
		M_OpenRowPartsLeft = 0;
		return;
	}
	M_OpenRow.Bytes.Append(Packet.Bytes);
	M_OpenRowPartsLeft = PartsLeft;
	if (PartsLeft == 0)
	{
		ReceiveRow(MoveTemp(M_OpenRow));
		M_OpenRow = FRow();
	}
}

void FCoopParisGrowthLink::ReceiveRow(FRow&& Row)
{
	if (bM_NeedsState)
	{
		KeepRow(MoveTemp(Row));
		return;
	}
	if (Row.Sequence <= M_GuestSequence)
	{
		return;
	}
	if (Row.Sequence != M_GuestSequence + 1)
	{
		AskForState();
		KeepRow(MoveTemp(Row));
		return;
	}
	if (not ApplyRow || not ApplyRow(Row.Bytes))
	{
		AskForState();
		return;
	}
	M_GuestSequence = Row.Sequence;
}

void FCoopParisGrowthLink::AskForState()
{
	bM_NeedsState = true;
	M_StateParts.Reset();
	M_StatePartCount = 0;
}

void FCoopParisGrowthLink::KeepRow(FRow&& Row)
{
	const bool bIsKnown = not M_KeptRows.IsEmpty() && Row.Sequence <= M_KeptRows.Last().Sequence;
	if (bIsKnown)
	{
		return;
	}
	if (M_KeptRows.Num() >= CoopParisGrowthLinkPrivate::MaxKeptRows)
	{
		// Too many for one wait. The state after these leaves a gap at worst, and a gap asks for the next state.
		M_KeptRows.Reset();
	}
	M_KeptRows.Add(MoveTemp(Row));
}
