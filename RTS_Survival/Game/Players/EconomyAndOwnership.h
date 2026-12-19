// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "RTSMatchSlots.h"
#include "RTS_Survival/Resources/ResourceTypes/ResourceTypes.h"

namespace RTSEconomyAndOwnership
{
	// Team rewards and recovery checks visit economic owners even during takeover.
	template<typename TVisitor>
	void ForEachHuman(TVisitor&& Visit)
	{
		FRTSPlayers::ForEachHuman(FRTSPlayers::CaptureRoles(), Visit);
	}

	/**
	 * @brief Prevent allied breaches even when a guest tank shares its collision channel with enemies.
	 * @param TankOwner Seat driving the tank.
	 * @param WallOwner INDEX_NONE when the wall has no RTS component.
	 * @param bBreachUnowned Whether this kit allows breaching ruins.
	 * @return True when ownership permits a breach after the class check.
	 */
	inline bool CanBreachWall(const int32 TankOwner, const int32 WallOwner, const bool bBreachUnowned)
	{
		if (not FRTSPlayers::IsHumanPlayer(TankOwner))
		{
			return false;
		}
		if (WallOwner == INDEX_NONE)
		{
			return bBreachUnowned;
		}
		if (not FRTSPlayers::HasMatchRoles())
		{
			return WallOwner != RTSPlayers::HumanPlayer;
		}
		return FRTSPlayers::IsNeutralOwner(WallOwner) ? bBreachUnowned
			: FRTSPlayers::AreHostile(TankOwner, WallOwner);
	}

	/**
	 * @brief Match wallets reject negative credits. Check capacity before debiting any input.
	 * @param Wallet Authoritative wallet of the converter's current owner.
	 * @param Deltas Signed production and consumption for a single tick.
	 * @return True when the wallet accepted both sides of the exchange.
	 */
	template<typename TWallet>
	bool ApplyMatchConversion(TWallet& Wallet, const TMap<ERTSResourceType, int32>& Deltas)
	{
		TMap<ERTSResourceType, int32> Costs;
		TMap<ERTSResourceType, int32> Gains;
		for (const auto& Delta : Deltas)
		{
			if (Delta.Value == MIN_int32)
			{
				return false;
			}
			if (Delta.Value < 0)
			{
				Costs.Add(Delta.Key, -Delta.Value);
				continue;
			}
			if (int64(Wallet.GetResourceAmount(Delta.Key)) + Delta.Value > Wallet.GetResourceStorage(Delta.Key))
			{
				return false;
			}
			Gains.Add(Delta.Key, Delta.Value);
		}
		return Wallet.PayForCosts(Costs) && Wallet.RefundCosts(Gains);
	}

	inline int32 WeaponOwner(const int32 ResolvedOwner)
	{
		if (FRTSPlayers::HasMatchRoles())
		{
			return FRTSPlayers::IsPlayerInMask(ResolvedOwner, FRTSPlayers::GetActivePlayersMask())
				? ResolvedOwner : INDEX_NONE;
		}
		return FRTSPlayers::IsNeutralOwner(ResolvedOwner) ? RTSPlayers::HumanPlayer : ResolvedOwner;
	}
}
