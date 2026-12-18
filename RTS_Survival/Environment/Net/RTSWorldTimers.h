// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "RTS_Survival/Environment/Net/RTSWorldEvent.h"

/** @brief Feed only display clocks so a timer reaching its end on a copy never completes an order. */
struct FRTSWorldTimers
{
	static constexpr int32 Size = 5;
	static constexpr float RateScale = 1000.f;
	static constexpr uint8 Capture = 0;
	static constexpr uint8 Scavenge = 1;
	static constexpr uint8 Flag = 4;

	/** @brief Keep the rate independent of the sampling interval for latest-wins checks.
	 * @param Out Wire field without the look mask.
	 * @param Kind Bar or flag.
	 * @param Player Flag owner or worker.
	 * @param Value Normalized fraction at the batch stamp.
	 * @param Rate Signed change per game second.
	 * @return Number of bytes written.
	 */
	static int32 Pack(TArrayView<uint8> Out, const uint8 Kind, const uint8 Player, const float Value, const float Rate)
	{
		if (Out.Num() < Size)
		{
			return 0;
		}
		const uint16 Fixed = uint16(RTSWorldEvent::Signed(Rate * RateScale));
		Out[0] = Kind;
		Out[1] = Player;
		Out[2] = uint8(FMath::RoundToInt(FMath::Clamp(Value, 0.f, 1.f) * MAX_uint8));
		Out[3] = uint8(Fixed);
		Out[4] = uint8(Fixed >> 8);
		return Size;
	}

	static float Predict(const float Value, const float Rate, const float Seconds)
	{
		return FMath::Clamp(Value + Rate * Seconds, 0.f, 1.f);
	}

	/** @brief Keep unsupported map actors off the timer feed.
	 * @param Actor Host actor being sampled.
	 * @param Field Core field selector.
	 * @param Out Timer payload destination.
	 * @return Payload length or zero when unsupported.
	 */
	static int32 Read(const AActor& Actor, uint8 Field, TArrayView<uint8> Out);
	/** @brief Correct a display clock without giving the copy completion authority.
	 * @param Actor Resolved map actor.
	 * @param Bytes Timer field.
	 * @param Late Seconds since sampling.
	 */
	static void Apply(AActor& Actor, TConstArrayView<uint8> Bytes, float Late);
};
