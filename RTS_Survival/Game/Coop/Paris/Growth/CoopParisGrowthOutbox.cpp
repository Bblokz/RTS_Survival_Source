// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CoopParisGrowthOutbox.h"

#include "RTS_Survival/Game/Coop/Paris/CoopParisEngine.h"

#include "CoopParisGrowthLink.h"

bool FCoopParisGrowthOutbox::AddRow(const TConstArrayView<uint8> Row, const uint32 Sequence)
{
	const int32 Count = FMath::Max(1, FMath::DivideAndRoundUp(Row.Num(), PacketBytes));
	if (M_WaitingRows + Count > MaxWaitingRows)
	{
		return false;
	}
	for (int32 Index = 0; Index < Count; ++Index)
	{
		FCoopParisGrowthPacket& Packet = M_Packets.AddDefaulted_GetRef();
		Packet.Sequence = Sequence;
		if (Count > 1)
		{
			// Counts the pieces of this row that still follow.
			Packet.Part = static_cast<uint16>(Count - 1 - Index) | PieceOfRow | (Index == 0 ? FirstOfRow : 0);
		}
		const int32 Start = Index * PacketBytes;
		Packet.Bytes = Row.Slice(Start, FMath::Min(PacketBytes, Row.Num() - Start));
	}
	M_WaitingRows += Count;
	return true;
}

void FCoopParisGrowthOutbox::AddState(const TConstArrayView<uint8> State, const uint32 Sequence)
{
	M_Packets.Append(FCoopParisGrowthLink::Split(State, Sequence));
}

void FCoopParisGrowthOutbox::Clear()
{
	M_Packets.Reset();
	M_Next = 0;
	M_WaitingRows = 0;
}

int32 FCoopParisGrowthOutbox::GetAllowed(const int64 Now, const int32 PacketsUnderWay)
{
	// Counted in thousandths of a packet, so short frames lose nothing.
	constexpr int64 PerPacket = CoopParis::MsPerSecond;
	const int64 Passed = FMath::Clamp<int64>(Now - M_LastSendAt, 0, CoopParis::MsPerSecond);
	M_LastSendAt = Now;
	M_Credit = FMath::Min(M_Credit + Passed * PacketsPerSecond, MaxPerFrame * PerPacket);
	const int32 Room = FMath::Max(0, MaxUnderWay - PacketsUnderWay);
	return FMath::Min3(GetWaiting(), Room, static_cast<int32>(M_Credit / PerPacket));
}

FCoopParisGrowthPacket FCoopParisGrowthOutbox::Take()
{
	if (not M_Packets.IsValidIndex(M_Next))
	{
		return FCoopParisGrowthPacket();
	}
	FCoopParisGrowthPacket Packet = MoveTemp(M_Packets[M_Next]);
	++M_Next;
	M_Credit = FMath::Max<int64>(0, M_Credit - CoopParis::MsPerSecond);
	M_WaitingRows -= Packet.PartCount == 0 ? 1 : 0;
	if (M_Next == M_Packets.Num())
	{
		Clear();
	}
	return Packet;
}
