#pragma once

#include "CoreMinimal.h"

/** @brief Unwind host reservations in reverse acquisition order on any early return before acceptance. */
class FRTSOrderReservation
{
public:
	FRTSOrderReservation() = default;
	FRTSOrderReservation(const FRTSOrderReservation&) = delete;
	FRTSOrderReservation& operator=(const FRTSOrderReservation&) = delete;

	~FRTSOrderReservation()
	{
		Revert();
	}

	void Acquire(TFunction<void()> Release)
	{
		if (not bM_Finished)
		{
			M_Releases.Add(MoveTemp(Release));
		}
	}

	void Commit()
	{
		bM_Finished = true;
		M_Releases.Reset();
	}

	void Revert()
	{
		if (bM_Finished)
		{
			return;
		}
		bM_Finished = true;
		auto Releases = MoveTemp(M_Releases);
		while (not Releases.IsEmpty())
		{
			auto Release = Releases.Pop(EAllowShrinking::No);
			Release();
		}
	}

private:
	bool bM_Finished = false;
	TArray<TFunction<void()>> M_Releases;
};
