// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

/** @brief Limit spare burst packets independently of the connection budget and yield to assured traffic. */
struct FRTSNetBurstCopyBudget
{
	static constexpr int32 BytesPerSecond = 3000;

	void Observe(const int64 Sent, const int64 Confirmed)
	{
		constexpr int64 EnablePercent = 2;
		constexpr int64 DisablePercent = 1;
		const int64 Lost = (Sent - Confirmed) * 100;
		bM_Enabled = bM_Enabled ? Lost > Sent * DisablePercent : Lost >= Sent * EnablePercent;
	}

	bool CanCopy(const double Now, const int32 Waiting) const
	{
		return bM_Enabled && Waiting == 0 && Now >= M_Resume;
	}

	void Refused(const double Now)
	{
		constexpr double CooldownSeconds = 1.;
		M_Resume = Now + CooldownSeconds;
	}

	// Charge the whole oldest overlapping tenth of a second, even across a second boundary.
	bool Reserve(const double Now, const int32 Bytes)
	{
		const int64 Slice = FMath::FloorToInt64(Now * SlicesPerSecond);
		int32 Total = Bytes;
		for (const auto& Bucket : M_Buckets)
		{
			if (Slice - Bucket.Slice <= SlicesPerSecond)
			{
				Total += Bucket.Bytes;
			}
		}
		if (Total > BytesPerSecond)
		{
			return false;
		}
		auto& Current = M_Buckets[Slice % UE_ARRAY_COUNT(M_Buckets)];
		Current.Bytes = Current.Slice == Slice ? Current.Bytes + Bytes : Bytes;
		Current.Slice = Slice;
		return true;
	}

private:
	static constexpr int32 SlicesPerSecond = 10;
	struct FBucket
	{
		int64 Slice = 0;
		int32 Bytes = 0;
	};
	FBucket M_Buckets[SlicesPerSecond + 1];
	double M_Resume = 0;
	bool bM_Enabled = false;
};
