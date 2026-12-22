#pragma once

#include "RTSVisionWire.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"

/** @brief Keep grants on the host. Only project a single viewer's state onto the link. */
struct FRTSMineKnowledge
{
	uint8 Owner = 0;
	uint8 Permanent = 0;
	uint64 Until[RTSVision::Last + 1] = {};

	void Reset(uint8 NewOwner, uint8 Allies)
	{
		*this = FRTSMineKnowledge();
		Owner = NewOwner;
		Permanent = Allies;
	}

	bool Reveal(const uint8 Viewer, const uint64 Expiry, const uint64 Now)
	{
		if (Viewer < RTSVision::Host || Viewer > RTSVision::Last || (Expiry && Expiry <= Now))
		{
			return false;
		}
		// Human grants are private. An allied AI's contact also reveals the mine to its team.
		const bool bMatch = FRTSPlayers::HasMatchRoles();
		if (bMatch ? not FRTSPlayers::IsPlayerInMask(Viewer, FRTSPlayers::CaptureRoles().Active)
			: Viewer > RTSVision::Guest)
		{
			return false;
		}
		const uint8 Recipients = bMatch && FRTSPlayers::IsValidAIPlayer(Viewer)
			? FRTSPlayers::GetFriendlyMask(Viewer) : FRTSPlayers::GetPlayerBit(Viewer);
		if (not Expiry)
		{
			Permanent |= Recipients;
			return true;
		}
		for (uint8 Recipient = RTSVision::Host; Recipient <= RTSVision::Last; ++Recipient)
		{
			if (FRTSPlayers::IsPlayerInMask(Recipient, Recipients))
			{
				Until[Recipient] = FMath::Max(Until[Recipient], Expiry);
			}
		}
		return true;
	}

	FRTSVisionRow View(const uint8 Viewer, const uint64 Now) const
	{
		FRTSVisionRow Result;
		if (Viewer < RTSVision::Host || Viewer > RTSVision::Last)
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
