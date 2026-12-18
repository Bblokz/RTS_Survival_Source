#pragma once

#include "CoreMinimal.h"

namespace RTSNetUnitValues
{
	constexpr int32 Extension = 1 << 15;
	constexpr int32 MaxPoints = (Extension << 8) - 1;
	constexpr uint8 CrewTimer = 2;
	constexpr float RateScale = 1000.f;

	inline int32 WriteHealth(const float Health, TArrayView<uint8> Out)
	{
		const int32 Points = FMath::RoundToInt(FMath::Clamp(Health, 0.f, float(MaxPoints)));
		const int32 Length = Points >= Extension ? 3 : 2;
		if (Out.Num() < Length)
		{
			return 0;
		}
		Out[0] = uint8(Points);
		Out[1] = uint8(Points >> 8);
		if (Length == 3)
		{
			Out[1] |= 0x80;
			Out[2] = uint8(Points >> 15);
		}
		return Length;
	}

	inline int32 ReadHealth(const TConstArrayView<uint8> Bytes)
	{
		if (Bytes.Num() < 2 || Bytes.Num() != 2 + (Bytes[1] >> 7))
		{
			return INDEX_NONE;
		}
		const int32 Low = Bytes[0] | ((Bytes[1] & 0x7f) << 8);
		return Bytes.Num() == 3 ? Low | (int32(Bytes[2]) << 15) : Low;
	}

	inline float Progress(const uint8 Value, const int16 Rate, const float Elapsed)
	{
		// Round once after adding the elapsed contribution to the quantized starting fraction.
		return float(FMath::Clamp(double(Value) / MAX_uint8 + Rate * double(Elapsed) / RateScale, 0., 1.));
	}
}
