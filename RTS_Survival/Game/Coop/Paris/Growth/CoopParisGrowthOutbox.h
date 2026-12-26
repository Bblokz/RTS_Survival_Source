// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Game/Coop/Paris/Match/CoopParisStatus.h"

/**
 * @brief What still has to go to the guest, in one queue, so a state and the rows around it keep their order. A big
 * state leaves spread over many frames: the engine closes a connection with too many reliable packets under way.
 */
class FCoopParisGrowthOutbox
{
public:
	/** Queues one live row; a long one becomes several packets. @return False when the queue is full. */
	bool AddRow(TConstArrayView<uint8> Row, uint32 Sequence);
	void AddState(TConstArrayView<uint8> State, uint32 Sequence);
	void Clear();

	/**
	 * @brief How many packets may leave now.
	 * @param Now Simulation milliseconds.
	 * @param PacketsUnderWay Reliable packets that the guest has not confirmed yet.
	 */
	int32 GetAllowed(int64 Now, int32 PacketsUnderWay);
	/** Call only after GetAllowed gave room for one more. */
	FCoopParisGrowthPacket Take();
	int32 GetWaiting() const { return M_Packets.Num() - M_Next; }
	bool GetHasState() const { return GetWaiting() > M_WaitingRows; }

	// One packet with its header still fits one network packet of the engine (1024 bytes).
	static constexpr int32 PacketBytes = 900;
	// The guest refuses longer ones; the limit of the replicated array.
	static constexpr int32 MaxPacketBytes = 1024;
	// Of the engine's 512; the other senders of this project stop at the same number.
	static constexpr int32 MaxUnderWay = 64;
	static constexpr int32 MaxPerFrame = 4;
	static constexpr int32 PacketsPerSecond = 80;
	static constexpr int32 MaxWaitingRows = 2048;

	// A row that needs several packets carries these in their part numbers; a row in one packet has part 0.
	static constexpr uint16 FirstOfRow = 0x8000;
	static constexpr uint16 PieceOfRow = 0x4000;

private:
	TArray<FCoopParisGrowthPacket> M_Packets;
	int32 M_Next = 0;
	int32 M_WaitingRows = 0;
	int64 M_LastSendAt = 0;
	int64 M_Credit = 0;
};
