#pragma once

#include "RTSVisionWire.h"

/** @brief Keep grants on the host. Only project a single viewer's state onto the link. */
struct FRTSMineKnowledge
{
	uint8 Owner = 0;
	uint8 Permanent = 0;
	uint64 Until[RTSVision::Enemy + 1] = {};

	void Reset(uint8 NewOwner, uint8 Allies)
	{
		*this = FRTSMineKnowledge();
		Owner = NewOwner;
		Permanent = Allies;
	}

	bool Reveal(const uint8 Viewer, const uint64 Expiry, const uint64 Now)
	{
		if (Viewer < RTSVision::Host || Viewer > RTSVision::Guest || (Expiry && Expiry <= Now))
		{
			return false;
		}
		if (not Expiry)
		{
			Permanent |= uint8(1 << (Viewer - 1));
		}
		Until[Viewer] = FMath::Max(Until[Viewer], Expiry);
		return true;
	}

	FRTSVisionRow View(const uint8 Viewer, const uint64 Now) const
	{
		FRTSVisionRow Result;
		if (Viewer < RTSVision::Host || Viewer > RTSVision::Enemy)
		{
			return Result;
		}
		Result.bEnabled = (Permanent & (1 << (Viewer - 1))) != 0;
		if (not Result.bEnabled && Until[Viewer] > Now)
		{
			Result.bEnabled = true;
			Result.Expiry = Until[Viewer];
		}
		return Result;
	}
};
