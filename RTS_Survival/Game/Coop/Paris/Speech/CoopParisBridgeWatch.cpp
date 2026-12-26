// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CoopParisBridgeWatch.h"

#include "RTS_Survival/Game/Coop/Paris/CoopParisEngine.h"

#include "Navigation/PathFollowingComponent.h"
#include "RTS_Survival/Game/Coop/Paris/CoopParisTypes.h"
#include "RTS_Survival/Game/GameState/GameUnitManager/GameUnitManager.h"
#include "RTS_Survival/Game/Players/RTSMatchSlots.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/Tanks/AITankMaster.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

namespace CoopParisBridgeWatchPrivate
{
	constexpr int64 LookIntervalMs = 1000;
	// A detour below this is no reason to speak.
	constexpr double ClearlyShorterCm = 4000.0;
	constexpr double SameGoalCm = 500.0;

	double GetLengthOver(const FVector& From, const FVector& Bridge, const FVector& To)
	{
		return FVector::Dist2D(From, Bridge) + FVector::Dist2D(Bridge, To);
	}

	/** @return On which side of the line through two bridges, so of the river, a point lies. */
	bool GetIsLeftOf(const FVector& LineStart, const FVector& LineEnd, const FVector& Point)
	{
		return FVector::CrossProduct(LineEnd - LineStart, Point - LineStart).Z > 0.0;
	}

	bool GetIsTooHeavy(const ATankMaster& Tank)
	{
		const URTSComponent* const Component = Tank.GetRTSComponent();
		if (not IsValid(Component) || Component->GetUnitType() != EAllUnitType::UNType_Tank)
		{
			return false;
		}
		const ETankSubtype Subtype = Component->GetSubtypeAsTankSubtype();
		return Global_GetIsMediumTank(Subtype) || Global_GetIsHeavyTank(Subtype);
	}

	/** @return Where the vehicle is driving to; unset while it stands. */
	TOptional<FVector> GetGoal(const ATankMaster& Tank)
	{
		const AAITankMaster* const Driver = Tank.GetAIController();
		const UPathFollowingComponent* const Path = IsValid(Driver) ? Driver->GetPathFollowingComponent() : nullptr;
		if (not IsValid(Path) || Path->GetStatus() != EPathFollowingStatus::Moving)
		{
			return {};
		}
		return Path->GetPathDestination();
	}
}

bool FCoopParisBridges::GetLeadsOverLight(const FVector& From, const FVector& To) const
{
	using namespace CoopParisBridgeWatchPrivate;
	if (not Light || Heavy.IsEmpty() || GetIsLeftOf(*Light, Heavy[0], From) == GetIsLeftOf(*Light, Heavy[0], To))
	{
		return false;
	}
	const double OverLight = GetLengthOver(From, *Light, To);
	return not Heavy.ContainsByPredicate([&From, &To, OverLight](const FVector& Bridge)
	{
		return GetLengthOver(From, Bridge, To) < OverLight + ClearlyShorterCm;
	});
}

uint8 FCoopParisBridgeWatch::Look(const UWorld& World, const FCoopParisBridges& Bridges, const int64 Now)
{
	using namespace CoopParisBridgeWatchPrivate;
	const UGameUnitManager* const Units = FRTS_Statics::GetGameUnitManager(&World);
	if (Now - M_LastLookAt < LookIntervalMs || not IsValid(Units))
	{
		return 0;
	}
	M_LastLookAt = Now;
	uint8 Players = 0;
	const uint8 Mask = FRTSPlayers::GetPlayerBit(FRTSMatchSlots::Host) | FRTSPlayers::GetPlayerBit(FRTSMatchSlots::Guest);
	for (const ATankMaster* const Tank : Units->GetTanksOfPlayers(Mask))
	{
		if (not IsValid(Tank) || not GetIsTooHeavy(*Tank))
		{
			continue;
		}
		const TOptional<FVector> Goal = GetGoal(*Tank);
		if (Goal && GetIsNewOrder(*Tank, *Goal) && Bridges.GetLeadsOverLight(Tank->GetActorLocation(), *Goal))
		{
			Players |= CoopParis::PlayerBit(static_cast<uint8>(FRTSPlayers::GetOwningPlayerOfActor(Tank)));
		}
	}
	return Players;
}

bool FCoopParisBridgeWatch::GetIsNewOrder(const ATankMaster& Tank, const FVector& Goal)
{
	using namespace CoopParisBridgeWatchPrivate;
	const TWeakObjectPtr<const ATankMaster> Key(&Tank);
	const FVector* const Last = M_Goals.Find(Key);
	const bool bIsNew = not Last || FVector::DistSquared2D(*Last, Goal) > FMath::Square(SameGoalCm);
	M_Goals.Add(Key, Goal);
	return bIsNew;
}
