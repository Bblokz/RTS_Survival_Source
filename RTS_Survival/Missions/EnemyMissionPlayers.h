#pragma once

#include "RTS_Survival/Game/Players/RTSMatchSlots.h"

class ANomadicVehicle;
class UGlobalAbilitiesManager;

namespace EnemyMissionPlayers
{
	inline uint8 Humans()
	{
		return FRTSPlayers::CaptureRoles().Human;
	}

	inline uint8 Preferred(const int32 Wave)
	{
		return (Wave & 1) == 0 ? FRTSMatchSlots::Host : FRTSMatchSlots::Guest;
	}

	inline uint8 PickHQ(const uint8 Living, const uint8 PreferredPlayer)
	{
		if (FRTSPlayers::IsPlayerInMask(PreferredPlayer, Living))
		{
			return PreferredPlayer;
		}
		if (FRTSPlayers::IsPlayerInMask(FRTSMatchSlots::Host, Living))
		{
			return FRTSMatchSlots::Host;
		}
		return FRTSPlayers::IsPlayerInMask(FRTSMatchSlots::Guest, Living) ? FRTSMatchSlots::Guest : RTSPlayers::NeutralOwner;
	}

	inline uint8 Nearest(const FVector& Origin, const FVector& Host, const FVector& Guest)
	{
		return FVector::DistSquared2D(Origin, Guest) < FVector::DistSquared2D(Origin, Host)
			? FRTSMatchSlots::Guest : FRTSMatchSlots::Host;
	}

	inline FVector ArrivalOffset(const FVector& HostStart, const FVector& GuestStart)
	{
		// Preserve the authored Z, including zero for terrain projection.
		return FVector(GuestStart.X - HostStart.X, GuestStart.Y - HostStart.Y, 0.f);
	}

	inline int32 EvidenceOwner(const int32 Caster, const FRTSPlayerRoles Roles)
	{
		return Roles.Human == RTSPlayers::HumanPlayerBit ? RTSPlayers::HumanPlayer : Caster;
	}

	inline int32 FallbackOwner(const int32 AuthoredPlayer, const int32 Enemy)
	{
		return AuthoredPlayer == RTSPlayers::FirstAIPlayer ? Enemy : AuthoredPlayer;
	}

	inline int32 SupportOwner(const int32 TriggerPlayer, const FRTSPlayerRoles Roles)
	{
		return FRTSPlayers::IsHumanPlayer(TriggerPlayer, Roles) ? TriggerPlayer : RTSPlayers::HumanPlayer;
	}

	inline bool Ready(const bool bHeld, const bool bLocalInteractive, const bool bRemoteInteractive)
	{
		return not bHeld && bLocalInteractive && bRemoteInteractive;
	}

	inline bool AllowDefeat(const bool bMatch, const bool bHQLoss, const bool bLivingHQ)
	{
		return not bMatch || (bHQLoss && not bLivingHQ);
	}

	inline bool AllFallen(const uint8 Fallen, const uint8 HumanMask)
	{
		return HumanMask != 0 && (Fallen & HumanMask) == HumanMask;
	}

	inline uint8 Visibility(const FRTSPlayerRoles Roles, const bool bHumanSight, const bool bAISight)
	{
		return (bHumanSight ? Roles.Human : 0) | (bAISight ? Roles.Active & ~Roles.Human : 0);
	}

	inline bool MatchesSide(const int32 Owner, const bool bHumanSide, const FRTSPlayerRoles Roles)
	{
		return bHumanSide ? FRTSPlayers::IsHumanPlayer(Owner, Roles) : FRTSPlayers::IsValidAIPlayer(Owner, Roles);
	}

	template<typename TQuery>
	FORCEINLINE int32 Total(const TQuery& Query, const uint8 Mask = Humans())
	{
		if (Mask == RTSPlayers::HumanPlayerBit)
		{
			return Query(FRTSMatchSlots::Host);
		}
		const int32 HostCount = FRTSPlayers::IsPlayerInMask(FRTSMatchSlots::Host, Mask) ? Query(FRTSMatchSlots::Host) : 0;
		return FRTSPlayers::IsPlayerInMask(FRTSMatchSlots::Guest, Mask)
			? HostCount + Query(FRTSMatchSlots::Guest) : HostCount;
	}

	template<typename TQuery>
	FORCEINLINE bool Any(const TQuery& Query, const uint8 Mask = Humans())
	{
		if (Mask == RTSPlayers::HumanPlayerBit)
		{
			return Query(FRTSMatchSlots::Host);
		}
		return (FRTSPlayers::IsPlayerInMask(FRTSMatchSlots::Host, Mask) && Query(FRTSMatchSlots::Host))
			|| (FRTSPlayers::IsPlayerInMask(FRTSMatchSlots::Guest, Mask) && Query(FRTSMatchSlots::Guest));
	}

	UGlobalAbilitiesManager* GuestAbilities(const UObject* Context);
	ANomadicVehicle* LivingHQ(const UObject* Context, uint8 Player);
	/** @brief Share attacks between surviving bases while keeping each route on one target.
	 * @param Context Mission world.
	 * @param Attacker AI seat whose relations govern target eligibility.
	 * @param PreferredPlayer First choice for this wave.
	 * @param Origin When supplied, prefer the nearest eligible base.
	 * @return A living hostile HQ or null.
	 */
	ANomadicVehicle* TargetHQ(const UObject* Context, int32 Attacker, uint8 PreferredPlayer,
		const FVector* Origin = nullptr);
}
