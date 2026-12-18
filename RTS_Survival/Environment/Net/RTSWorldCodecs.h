// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "RTS_Survival/Environment/Net/RTSWorldEvent.h"

struct FWallHoleFieldBreach;
struct FFrozenLakeIceDisc;

namespace RTSWorldHoles
{
	uint64 Pack(double Value, double Start, double Width, int32 Bits);
	double Unpack(uint64 Value, double Start, double Width, int32 Bits);
}

namespace RTSWorldBreaches
{
	void Append(TArray<uint8>& Bytes, const FWallHoleFieldBreach& Breach, uint8 Travel);
	FWallHoleFieldBreach Read(RTSWorldEvent::FBytes Bytes);
}

namespace RTSWorldPieces
{
	void AppendIndex(TArray<uint8>& Bytes, uint32 Distance);
	/** @brief Reject truncated distances before moving an instance.
	 * @param Bytes Sorted distances or one absolute index.
	 * @param Offset First unread byte, advanced while decoding.
	 * @param Index Previous index, replaced on success.
	 * @param bDelta Select the fixed-width absolute index.
	 * @return True for a complete in-range integer.
	 */
	bool ReadIndex(RTSWorldEvent::FBytes Bytes, int32& Offset, int32& Index, bool bDelta);
	void AppendDisc(TArray<uint8>& Bytes, const FFrozenLakeIceDisc& Hole);
	FFrozenLakeIceDisc ReadDisc(RTSWorldEvent::FBytes Bytes);
}
