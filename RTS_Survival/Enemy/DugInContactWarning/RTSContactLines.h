#pragma once

#include "CoreMinimal.h"

namespace RTSContactLines
{
	// Zero in either half means the host could not queue that line.
	constexpr int32 HalfBits = 16;

	constexpr int32 Pack(const int32 CrewIndex, const int32 AdvisorIndex)
	{
		return int32(uint16(CrewIndex + 1) | (uint32(AdvisorIndex + 1) << HalfBits));
	}

	constexpr int32 Crew(const int32 Pair)
	{
		return int32(uint16(Pair)) - 1;
	}

	constexpr int32 Advisor(const int32 Pair)
	{
		return int32(uint32(Pair) >> HalfBits) - 1;
	}
}
