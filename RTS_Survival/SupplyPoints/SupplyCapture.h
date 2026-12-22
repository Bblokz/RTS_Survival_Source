// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Utils/CollisionSetup/TriggerOverlapLogic.h"

class UGameUnitManager;

namespace SupplyCapture
{
	inline ETriggerOverlapLogic ScavengeOverlap(const bool bMatch)
	{
		return bMatch ? ETriggerOverlapLogic::OverlapBoth : ETriggerOverlapLogic::OverlapPlayer;
	}

	inline bool IsLegacyEnemyGate(const bool bPlaced, const int32 GateOwner, const int32 AllowedPlayer)
	{
		return bPlaced && GateOwner == RTSPlayers::FirstAIPlayer && AllowedPlayer == RTSPlayers::FirstAIPlayer;
	}

	inline uint8 CaptorMask(const int32 Configured, const FRTSPlayerRoles Roles)
	{
		if (Configured != RTSPlayers::HumanPlayer)
		{
			return FRTSPlayers::GetPlayerBit(Configured);
		}
		const uint8 Humans = Roles.Human & Roles.Active;
		return FRTSPlayers::HasMatchRoles() ? Humans & FRTSPlayers::GetFriendlyMask(Configured) : Humans;
	}

	/**
	 * @brief A shared capture must select the same winner for the transfer and the mission callback.
	 * @param UnitManager Authoritative roster.
	 * @param Mask Eligible seats.
	 * @param TruckLocation Search centre.
	 * @param RadiusSquared Maximum squared planar distance.
	 * @param bIncludeVehicles Whether vehicles may win.
	 * @return Capturing seat or INDEX_NONE when no eligible unit is close enough.
	 */
	int32 FindClosestCaptor(const UGameUnitManager& UnitManager, uint8 Mask, const FVector& TruckLocation,
	                        float RadiusSquared, bool bIncludeVehicles);

	/** @brief Keep the closest eligible captor across infantry and vehicles, breaking ties by seat. */
	struct FCaptor
	{
		double DistanceSquared;
		int32 Owner = INDEX_NONE;

		/**
		 * @brief A later candidate can win regardless of the order of the unit buckets.
		 * @param Candidate Current unit owner.
		 * @param CandidateDistanceSquared Planar distance squared to the truck.
		 * @param Mask Eligible captors for this truck.
		 */
		void Consider(const int32 Candidate, const double CandidateDistanceSquared, const uint8 Mask)
		{
			if (not FRTSPlayers::IsPlayerInMask(Candidate, Mask) || CandidateDistanceSquared > DistanceSquared)
			{
				return;
			}
			if (CandidateDistanceSquared == DistanceSquared && Owner != INDEX_NONE && Candidate >= Owner)
			{
				return;
			}
			Owner = Candidate;
			DistanceSquared = CandidateDistanceSquared;
		}
	};
}
