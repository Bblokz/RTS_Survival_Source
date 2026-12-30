#include "RTSOrderSession.h"
#include "../Resume/RTSResumeBindings.h"
#include "../Players/RTSOwnerSession.h"
#include "RTSOrderExecutor.h"
#include "EngineUtils.h"
#include "GameFramework/HUD.h"
#include "RTS_Survival/Game/Net/Start/RTSMatchStart.h"
#include "RTS_Survival/Game/Net/State/RTSNetStateChannel.h"
#include "RTS_Survival/Game/Players/RTSPlayerStatesSubsystem.h"
#include "RTS_Survival/Player/CPPController.h"

FRTSOrderFeedback::FNotice FRTSOrderFeedback::Notice;

void FRTSOrderFeedback::RejectLocal(UWorld& World, const FRTSOrderIntent& Intent, const ERTSOrderReason Reason)
{
	FRTSOrderReceipt Failed;
	Failed.Reason = Reason;
#if RTS_WITH_MAP_TESTS
	const auto* const Context = FRTSMatchStart::Find(&World);
	if (Context && Context->Smoke.Live)
	{
		UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE LIVE receipt id=0 tick=0 accepted=0 reason=%u rev=0 at=%lld local=1 type=%u kind=%u"),
			uint32(Reason), RTSStart::Now(), uint32(Intent.Type), uint32(Intent.Kind));
	}
#endif
	Notice.Broadcast(World, Intent, Failed);
}

FText FRTSOrderFeedback::Show(ACPPController* Issuer, const FRTSOrderReceipt& Result)
{
	if (not IsValid(Issuer) || not Issuer->IsLocalController())
	{
		return FText::GetEmpty();
	}
	FText Message;
	switch (Result.Reason)
	{
	case ERTSOrderReason::None:
		if (Result.Accepted)
		{
			return FText::GetEmpty();
		}
		Message = NSLOCTEXT("Orders", "Pending", "Order pending");
		break;
	case ERTSOrderReason::RateLimited:
		Message = FText::Format(NSLOCTEXT("Orders", "Rate", "Too many orders. Wait {0} ms."), Result.RetryMs);
		break;
	case ERTSOrderReason::Queue:
		Message = NSLOCTEXT("Orders", "Queue", "One or more units cannot carry out this order.");
		break;
	case ERTSOrderReason::Placement:
		Message = NSLOCTEXT("Orders", "Placement", "This location is unavailable.");
		break;
	case ERTSOrderReason::Expired:
		Message = NSLOCTEXT("Orders", "Expired", "Result expired. Check current orders before issuing again.");
		break;
	case ERTSOrderReason::Paused:
		Message = NSLOCTEXT("Orders", "Pause", "Orders are unavailable while paused.");
		break;
	default:
		Message = NSLOCTEXT("Orders", "Refused", "Order unavailable.");
	}
	Issuer->ClientMessage(Message.ToString());
	return Message;
}

bool FRTSOrderSession::Handles(const ERTSControl Kind, const bool bHost)
{
	return bHost ? Kind == RTSOrders::Part || Kind == RTSOrders::Query
		: Kind == RTSOrders::Receipt || Kind == RTSOrders::Reply || Kind == RTSOrders::Bind || Kind == RTSOrders::Unbind;
}

void FRTSOrderSession::Install(UWorld& World, const bool bHost)
{
#if RTS_WITH_MAP_TESTS
	Smoke.Install();
#endif
	DrawHandle = AHUD::OnHUDPostRender.AddSP(AsShared(), &FRTSOrderSession::DrawFeedback);
	if (not bHost)
	{
		return;
	}
	for (TActorIterator<AActor> It(&World); It; ++It)
	{
		Resolver.Track(*It);
	}
	Spawn = World.AddOnActorSpawnedHandler(FOnActorSpawned::FDelegate::CreateSP(AsShared(), &FRTSOrderSession::TrackActor));
}

void FRTSOrderSession::TrackActor(AActor* Actor)
{
	Resolver.Track(Actor);
}

void FRTSOrderSession::Clear(UWorld& World)
{
	bOpen = false;
	AHUD::OnHUDPostRender.Remove(DrawHandle);
	if (Spawn.IsValid())
	{
		World.RemoveOnActorSpawnedHandler(Spawn);
		Spawn.Reset();
	}
	Pending.Reset();
	Outgoing.Reset();
}

void FRTSOrderSession::Queue(const ERTSControl Kind, FRTSStartWire Wire)
{
	constexpr int32 MaxQueued = RTSOrders::MaxPending * 24;
	if (Outgoing.Num() >= MaxQueued)
	{
		bOpen = false;
		return;
	}
	Outgoing.Add(FPacket{Kind, MoveTemp(Wire)});
}

void FRTSOrderSession::Respond(const FRTSOrderReceipt& Result, const bool bImmediate)
{
	// Pre-execution denials and replays are queryable from the inbox history.
	if (bImmediate && Outgoing.Num() >= RTSOrders::MaxPending)
	{
		return;
	}
	if (Result.Id)
	{
		FRTSStartWire Wire;
		Result.Write(Wire);
		Queue(RTSOrders::Receipt, MoveTemp(Wire));
	}
}

void FRTSOrderSession::Finish(UWorld& World, const FRTSOrderReceipt& Result)
{
	if (auto* Start = FRTSMatchStart::Find(&World); Start && Start->Resume)
	{
		Start->Resume->FocusByRequest.Remove(Result.Id);
	}
	FRTSOrderFeedback Feedback;
	if (not bOpen || not Pending.RemoveAndCopyValue(Result.Id, Feedback))
	{
		return;
	}
	if (Result.Accepted)
	{
		// Before the preview stops: the preview still knows which building the expansion belongs to.
		Announce(Feedback, PreviewId == Result.Id);
	}
	if (PreviewId == Result.Id)
	{
		PreviewId = 0;
		auto* const Controller = Feedback.Issuer.Get();
		if (Result.Accepted && Controller && Controller->GetIsPreviewBuildingActive()
			&& PreviewMode == uint8(Controller->M_IsBuildingPreviewModeActive)
			&& (Feedback.Intent.Type != ERTSPlayerCommandType::TrainerQueueFieldDefense || not Controller->bIsHoldingShift))
		{
			Controller->StopBuildingPreviewMode();
		}
	}
	const double Now = FPlatformTime::Seconds();
	constexpr double WarningInterval = 1.;
	if (Result.Reason != ERTSOrderReason::RateLimited || Now - LastWarning >= WarningInterval)
	{
		const FText Message = FRTSOrderFeedback::Show(Feedback.Issuer.Get(), Result);
		if (Result.Reason != ERTSOrderReason::None)
		{
			RememberRefusal(Feedback, Result, Message);
		}
		if (Result.Reason == ERTSOrderReason::RateLimited)
		{
			LastWarning = Now;
		}
	}
	UE_LOG(LogTemp, Log, TEXT("RTS_ORDER receipt id=%u tick=%u accepted=%u reason=%u ms=%.2f"),
		Result.Id, Result.Tick, Result.Accepted, uint32(Result.Reason), (Now - Feedback.Sent) * 1000.);
#if RTS_WITH_MAP_TESTS
	if (const auto* Context = FRTSMatchStart::Find(&World); Context && Context->Smoke.Live)
	{
		UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE LIVE receipt id=%u tick=%u accepted=%u reason=%u rev=%u at=%lld"),
			Result.Id, Result.Tick, Result.Accepted, uint32(Result.Reason), Result.Revision, RTSStart::Now());
	}
	Smoke.Report(World, Result.Accepted ? TEXT("OrderReceipt") : TEXT("OrderRejected"), Result);
#endif
	FRTSOrderFeedback::Notice.Broadcast(World, Feedback.Intent, Result);
}

bool FRTSOrderSession::Receive(FRTSMatchStart& Start, const ERTSControl Kind, FRTSStartWire Body)
{
	UWorld* const World = Start.World.Get();
	if (bRemoteClosed || not bOpen || not Start.bReleased || not World || not Handles(Kind, Start.bHost) || not Body.bValid
		|| Body.Cursor < 0 || Body.Cursor > Body.Data.Num() || Body.Data.Num() - Body.Cursor > FRTSControlPacket::MaxPayload)
	{
		UE_LOG(LogTemp, Warning, TEXT("RTS_ORDER refused kind=%d closed=%d open=%d released=%d valid=%d bytes=%d cursor=%d"),
			int32(Kind), bRemoteClosed, bOpen, Start.bReleased, Body.bValid, Body.Data.Num(), Body.Cursor);
		return false;
	}
	Body.Data.RemoveAt(0, Body.Cursor, EAllowShrinking::No);
	Body.Cursor = 0;
	const double Now = FPlatformTime::Seconds();
	if (Kind == RTSOrders::Part)
	{
		if (Start.bHost && Start.Owner && Start.Owner->Remote.Phase != EOwnerPhase::Interactive)
		{
			UE_LOG(LogTemp, Warning, TEXT("RTS_ORDER refused kind=%d owner_phase=%d"),
				int32(Kind), int32(Start.Owner->Remote.Phase));
			return false;
		}
		FRTSOrderReceipt Result;
		const bool bValid = Remote.Receive(MoveTemp(Body), Now, Result, Start.HeldByPause() || Start.CoopBlocked());
		if (Result.Id && Result.Reason != ERTSOrderReason::RateLimited)
		{
			UE_LOG(LogTemp, Log, TEXT("RTS_ORDER immediate id=%u reason=%u"), Result.Id, uint32(Result.Reason));
		}
		Respond(Result, true);
		return bValid && bOpen;
	}
	if (Kind == RTSOrders::Query)
	{
		FRTSStartWire Reply;
		const bool bValid = Remote.Query(MoveTemp(Body), Now, Reply);
		if (not Reply.Data.IsEmpty() && Outgoing.Num() < RTSOrders::MaxPending)
		{
			Queue(RTSOrders::Reply, MoveTemp(Reply));
		}
		return bValid && bOpen;
	}
	if (Kind == RTSOrders::Bind || Kind == RTSOrders::Unbind)
	{
		return Resolver.Apply(MoveTemp(Body), Kind == RTSOrders::Unbind);
	}
	const uint32 HighWater = Kind == RTSOrders::Reply ? Body.Number() : RTSOrders::LastId;
	FRTSOrderReceipt Result;
	if (not Result.Read(Body) || Result.Id >= NextId || Result.Id > HighWater || Result.Reason == ERTSOrderReason::Gap)
	{
		return false;
	}
	const auto* const Expected = Pending.Find(Result.Id);
	if (Expected && not Result.Errors.IsEmpty() && Result.Errors.Num() != Expected->Intent.Sources.Num())
	{
		return false;
	}
	#if RTS_WITH_MAP_TESTS
	Start.Smoke.GuardReceipt(Result);
#endif
	Finish(*World, Result);
	return true;
}

bool FRTSOrderSession::Route(ACPPController& Issuer, const FRTSPlayerCommand& Command, FRTSPlayerCommandResult& Result)
{
	auto* const World = Issuer.GetWorld();
	// M2 stages both armies locally. There are no S4 seats or inboxes in that test.
	const auto* Start = FRTSMatchStart::Find(World);
	if ((Start && Start->bLegacyFight && Start->bHost)
		|| (not Start && (not World || World->GetNetMode() != NM_Client)))
	{
		return false;
	}
	Result.PendingId = SubmitIntent(Issuer, Command);
	return true;
}

uint32 FRTSOrderSession::SubmitIntent(ACPPController& Issuer, const FRTSPlayerCommand& Command)
{
	auto* const World = Issuer.GetWorld();
	auto* const Start = FRTSMatchStart::Find(World);
	const auto Session = Start ? Start->Orders : nullptr;
	auto* const Slots = URTSPlayerStatesSubsystem::Match(World);
	if (Start && Start->Resume && Start->Resume->Host.Phase == ERTSReturnPhase::Delegated)
	{
		return FRTSResumeBindings::Submit(*Start, Issuer, Command);
	}
	if (Start && ((Start->Owner && Start->Owner->Local.Phase != EOwnerPhase::Interactive)
		|| (Start->Resume && (Start->Resume->Blocked() || Start->Resume->bAwaitingRights))))
	{
		FRTSOrderIntent Refused;
		Refused.Type = Command.Type;
		Refused.Kind = Command.UnitOrderKind;
		FRTSOrderFeedback::RejectLocal(*World, Refused, ERTSOrderReason::Paused);
		return 0;
	}
	auto* const Stream = Start ? Start->Channel.Get() : nullptr;
	uint32 Id = 0;
	if (Session && Stream && Slots && Issuer.IsLocalController()
		&& World->GetSubsystem<URTSPlayerStatesSubsystem>()->GetRegisteredSlot(&Issuer) == Slots->Viewer())
	{
		Id = Session->SubmitGroup(*Start, Issuer, Command);
	}
	if (not Id)
	{
		FRTSOrderReceipt Failed;
		Failed.Reason = ERTSOrderReason::Unavailable;
		const FText Message = FRTSOrderFeedback::Show(&Issuer, Failed);
		if (Session)
		{
			Session->RememberRefusal(FRTSOrderFeedback(), Failed, Message);
		}
		if (World)
		{
			FRTSOrderIntent Refused;
			Refused.Type = Command.Type;
			Refused.Kind = Command.UnitOrderKind;
			FRTSOrderFeedback::RejectLocal(*World, Refused, Failed.Reason);
		}
	}
	return Id;
}

bool FRTSOrderSession::HasPendingPlacement(const ACPPController& Issuer)
{
	const auto* const Start = FRTSMatchStart::Find(Issuer.GetWorld());
	return Start && Start->Orders && Start->Orders->PreviewId != 0;
}

void FRTSOrderSession::DetachPreview(ACPPController& Issuer)
{
	auto* const Start = FRTSMatchStart::Find(Issuer.GetWorld());
	if (Start && Start->Orders)
	{
		Start->Orders->PreviewId = 0;
	}
}

uint32 FRTSOrderSession::SubmitGroup(FRTSMatchStart& Start, ACPPController& Issuer, const FRTSPlayerCommand& Command)
{
	using T = ERTSPlayerCommandType;
	using namespace RTSOrders;
	auto* const Stream = Start.Channel.Get();
	const bool bIndependent = Command.Type >= T::UnitOrder && Command.Type <= T::SetResourceConversionEnabled
		&& Command.UnitOrderKind < ERTSUnitOrderKind::FieldConstruction;
	if (Command.Units.Num() <= MaxSources || not bIndependent)
	{
		FRTSOrderIntent Intent;
		return Stream && Resolver.Build(Stream, Command, Intent) ? Enqueue(Start, Intent, &Issuer) : 0;
	}
	if (not Stream || Command.Units.Num() > (MaxPending - Pending.Num()) * MaxSources)
	{
		return 0;
	}
	FRTSPlayerCommand SliceCommand = Command;
	TSet<uint64> Seen;
	TArray<FRTSOrderIntent> Groups;
	for (int32 Offset = 0; Offset < Command.Units.Num(); Offset += MaxSources)
	{
		SliceCommand.Units.Reset();
		SliceCommand.Units.Append(Command.Units.GetData() + Offset, FMath::Min(MaxSources, Command.Units.Num() - Offset));
		auto& Group = Groups.AddDefaulted_GetRef();
		TArray<uint8> Encoded;
		if (not Resolver.Build(Stream, SliceCommand, Group) || not FRTSOrderCodec::Encode(Group, Encoded))
		{
			return 0;
		}
		for (const auto& Key : Group.Sources)
		{
			Seen.Add(Key.Address.Key());
		}
	}
	if (Seen.Num() != Command.Units.Num() || NextId > LastId - uint32(Groups.Num()) + 1)
	{
		return 0;
	}
	const uint32 First = NextId;
	for (const auto& Group : Groups)
	{
		if (not Enqueue(Start, Group, &Issuer))
		{
			return 0;
		}
	}
	return First;
}

uint32 FRTSOrderSession::Enqueue(FRTSMatchStart& Start, const FRTSOrderIntent& Intent, ACPPController* Issuer)
{
	auto* const World = Start.World.Get();
	TArray<uint8> Bytes;
	using T = ERTSPlayerCommandType;
	const bool bPreview = Issuer && Issuer->GetIsPreviewBuildingActive()
		&& ((Intent.Type >= T::TrainerQueueFieldDefense && Intent.Type <= T::StartBxpConstruction)
			|| Intent.Kind == ERTSUnitOrderKind::FieldConstruction || Intent.Kind == ERTSUnitOrderKind::CreateBuildingAtLocation);
	if ((bPreview && PreviewId) || Start.CoopBlocked() || not bOpen || not World || Start.HeldByPause() || not Start.bReleased || Start.Failed()
		|| Pending.Num() >= RTSOrders::MaxPending || NextId > RTSOrders::LastId || not FRTSOrderCodec::Encode(Intent, Bytes))
	{
		return 0;
	}
	const uint32 Id = NextId++;
	if (bPreview)
	{
		PreviewId = Id;
		PreviewMode = uint8(Issuer->M_IsBuildingPreviewModeActive);
	}
	const double Now = FPlatformTime::Seconds();
	Pending.Add(Id, FRTSOrderFeedback{Now, Now + RTSOrders::Timeout, Intent, Issuer});
	auto Parts = FRTSOrderCodec::Parts(Id, Bytes);
	FRTSOrderReceipt Immediate;
	for (auto& Packet : Parts)
	{
		if (Start.bHost)
		{
			Local.Receive(MoveTemp(Packet), Now, Immediate);
			continue;
		}
		Queue(RTSOrders::Part, MoveTemp(Packet));
	}
	FRTSOrderReceipt Submitted;
	Submitted.Id = Id;
	UE_LOG(LogTemp, Log, TEXT("RTS_ORDER request id=%u frame=%llu type=%u kind=%u"), Id, uint64(GFrameCounter), uint32(Intent.Type), uint32(Intent.Kind));
	FRTSOrderFeedback::Show(Issuer, Submitted);
#if RTS_WITH_MAP_TESTS
	Smoke.Report(*World, TEXT("OrderRequest"), Submitted);
#endif
	FRTSOrderFeedback::Notice.Broadcast(*World, Intent, Submitted);
	if (Immediate.Id)
	{
		Finish(*World, Immediate);
	}
	return Id;
}

void FRTSOrderSession::Boundary(FRTSMatchStart& Start)
{
	auto* const World = Start.World.Get();
	if (not World || not bOpen || not Start.bHost || Start.Failed() || not Start.bReleased)
	{
		return;
	}
	const auto Execute = [this, &Start, World](FRTSOrderWork& Work, const uint8 Driver)
	{
		Work.Result.Tick = Start.SimulationTick();
		if (not bOpen || Start.HeldByPause() || World->bIsTearingDown)
		{
			Work.Result.Reason = ERTSOrderReason::Paused;
			return;
		}
#if RTS_WITH_MAP_TESTS
		const bool bObserve = Smoke.bEnabled && Driver == FRTSMatchSlots::Guest;
		if (bObserve)
		{
			Smoke.Observe(*World, *this, Work, false);
		}
#endif
		if (Driver == FRTSMatchSlots::Host && Work.Intent.Kind == ERTSUnitOrderKind::PDMerge)
		{
			// Only the authoritative local inbox can restore consent from the originating request.
			const auto* const LocalOrder = Pending.Find(Work.Id);
			if (LocalOrder && LocalOrder->Intent.PDMergeOffer && LocalOrder->Intent.PDMergeOffer->HostOriginals)
			{
				Work.Intent.PDMergeOffer = LocalOrder->Intent.PDMergeOffer;
			}
		}
		FRTSOrderExecutor::Execute(*World, Resolver, Driver, Work);
#if RTS_WITH_MAP_TESTS
		if (Work.Intent.Type == ERTSPlayerCommandType::TrainerQueueAdd && not Work.Result.Accepted
			&& (Driver == FRTSMatchSlots::Host || Driver == FRTSMatchSlots::Guest))
		{
			++TrainingRefusals[Driver - 1];
		}
		if (bObserve)
		{
			Smoke.Observe(*World, *this, Work, true);
		}
#endif
		if (Work.Result.Accepted)
		{
			if (Driver == FRTSMatchSlots::Guest)
			{
				for (const auto& Source : Work.Intent.Sources)
				{
					Resolver.DirtyOwner(Source.Address.Key());
				}
			}
			Work.Result.Revision = Start.Owner && Driver == FRTSMatchSlots::Guest
				? Start.Owner->RequireRevision() : ++Revision;
			if (Start.Resume && Driver == FRTSMatchSlots::Guest)
			{
				Start.Resume->LastGuestCommit = Work.Id;
			}
		}
#if RTS_WITH_MAP_TESTS
		if (Driver == FRTSMatchSlots::Guest)
		{
			Start.Smoke.GuardReceipt(Work.Result);
		}
		if (Start.Smoke.Live)
		{
			UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE LIVE effect seat=%u id=%u tick=%u accepted=%u reason=%u rev=%u at=%lld"),
				Driver, Work.Id, Work.Result.Tick, Work.Result.Accepted, uint32(Work.Result.Reason), Work.Result.Revision, RTSStart::Now());
		}
		Smoke.Report(*World, TEXT("OrderEffect"), Work.Result);
#endif
		UE_LOG(LogTemp, Log, TEXT("RTS_ORDER effect seat=%u id=%u tick=%u accepted=%u reason=%u type=%u kind=%u subtype=%u"),
			Driver, Work.Id, Work.Result.Tick, Work.Result.Accepted, uint32(Work.Result.Reason),
			uint32(Work.Intent.Type), uint32(Work.Intent.Kind), uint32(Work.Intent.Subtype));
	};
	Local.Drain([&Execute](FRTSOrderWork& Work)
	{
		Execute(Work, FRTSMatchSlots::Host);
	}, [this, World](const FRTSOrderReceipt& Result)
	{
		Finish(*World, Result);
	});
	if (bRemoteClosed)
	{
		return;
	}
	Remote.Drain([&Execute](FRTSOrderWork& Work)
	{
		Execute(Work, FRTSMatchSlots::Guest);
	}, [this](const FRTSOrderReceipt& Result)
	{
		Respond(Result);
	});
}

void FRTSOrderSession::Pump(FRTSMatchStart& Start, TFunctionRef<bool(ERTSControl, const FRTSStartWire&)> Send)
{
	const double Now = FPlatformTime::Seconds();
#if RTS_WITH_MAP_TESTS
	Smoke.Tick(Start, *this);
#endif
	FRTSOrderReceipt Expired;
	if (Start.bHost && Remote.Expire(Now, Expired))
	{
		Respond(Expired);
	}
	if (not Start.bHost)
	{
		if (auto* const Channel = Start.Channel.Get())
		{
			Resolver.ApplyPawnOwners(*Channel);
		}
		for (auto& Pair : Pending)
		{
			if (Now < Pair.Value.QueryAt)
			{
				continue;
			}
			FRTSStartWire Query;
			Query.Put(Pair.Key);
			Queue(RTSOrders::Query, MoveTemp(Query));
			Pair.Value.QueryAt = Now + RTSOrders::Timeout;
		}
	}
	SendCredit = FMath::Min(FRTSOrderQuota::BytesPerSecond * FRTSOrderQuota::BurstSeconds,
		SendCredit + (Now - Refilled) * FRTSOrderQuota::BytesPerSecond);
	Refilled = Now;
	constexpr int32 PerPump = 8;
	for (int32 Index = 0; Index < PerPump && not Outgoing.IsEmpty(); ++Index)
	{
		const auto Packet = Outgoing[0];
		const double Charge = Start.bHost ? 0. : Packet.Wire.Data.Num() + RTSOrders::FrameBytes;
		if (Charge > SendCredit || not Send(Packet.Kind, Packet.Wire))
		{
			return;
		}
		SendCredit -= Charge;
		Outgoing.RemoveAt(0, 1, EAllowShrinking::No);
	}
	auto* const Stream = Start.Channel.Get();
	if (not Stream || not Start.bHost || not Outgoing.IsEmpty())
	{
		return;
	}
	while (Outgoing.Num() < PerPump)
	{
		FRTSStartWire Wire;
		if (not Resolver.PollNewOwned(*Stream, Wire))
		{
			break;
		}
		Queue(RTSOrders::Bind, MoveTemp(Wire));
	}
	if (Outgoing.Num() >= PerPump)
	{
		return;
	}
	constexpr int32 ScanBudget = 128;
	const int32 Count = FMath::Min(ScanBudget, Resolver.Candidates.Num());
	for (int32 Index = 0; Index < Count; ++Index)
	{
		bool bRemove = false;
		FRTSStartWire Wire;
		if (Resolver.Poll(*Stream, Wire, bRemove))
		{
			Queue(bRemove ? RTSOrders::Unbind : RTSOrders::Bind, MoveTemp(Wire));
		}
		if (Outgoing.Num() >= PerPump)
		{
			break;
		}
	}
}
