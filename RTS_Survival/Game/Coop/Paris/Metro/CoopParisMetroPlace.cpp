// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CoopParisMetroPlace.h"

#include "RTS_Survival/Game/Coop/Paris/CoopParisEngine.h"

#include "RTS_Survival/Game/Coop/Paris/Enemy/CoopParisSetDown.h"
#include "RTS_Survival/Game/GameState/GameUnitManager/GameUnitManager.h"
#include "RTS_Survival/Game/Players/RTSMatchSlots.h"
#include "RTS_Survival/Missions/PlayerAirDrop/BuildingFreeDropSpots.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"

namespace CoopParisMetroPlacePrivate
{
	constexpr float ClearanceCm = 200.f;
	// A squad spreads over a few metres while its soldiers appear.
	constexpr double SquadDistanceCm = 500.0;

	template <typename UnitType>
	bool GetHasUnitNear(const TConstArrayView<UnitType*> Units, const FVector& Place, const float RadiusCm,
	                    const bool bOnFootOnly = false)
	{
		for (UnitType* const Unit : Units)
		{
			if (not RTSFunctionLibrary::RTSIsValid(Unit) || FVector::Dist2D(Unit->GetActorLocation(), Place) > RadiusCm)
			{
				continue;
			}
			const ASquadUnit* const Soldier = Cast<ASquadUnit>(static_cast<AActor*>(Unit));
			if (not bOnFootOnly || (Soldier && not Soldier->GetIsSquadInsideCargo()))
			{
				return true;
			}
		}
		return false;
	}
}

FCoopParisMetroSight CoopParisMetroPlace::Look(const UWorld& World, const FVector& Door, const float FindRadiusCm,
                                               const float HoldRadiusCm)
{
	using namespace CoopParisMetroPlacePrivate;
	FCoopParisMetroSight Sight;
	const UGameUnitManager* const Units = FRTS_Statics::GetGameUnitManager(&World);
	if (not IsValid(Units))
	{
		return Sight;
	}
	constexpr bool bOnFootOnly = true;
	for (const uint8 Player : {FRTSMatchSlots::Host, FRTSMatchSlots::Guest})
	{
		const TConstArrayView<ASquadUnit*> Soldiers = Units->GetSquadUnitsOfPlayerView(Player);
		Sight.bIsInfantryAtDoor = Sight.bIsInfantryAtDoor || GetHasUnitNear(Soldiers, Door, HoldRadiusCm, bOnFootOnly);
		Sight.bIsPlayerNear = Sight.bIsPlayerNear || Sight.bIsInfantryAtDoor
			|| GetHasUnitNear(Soldiers, Door, FindRadiusCm)
			|| GetHasUnitNear(Units->GetTanksOfPlayerView(Player), Door, FindRadiusCm);
	}
	Sight.bIsEnemyAtDoor = GetHasUnitNear(Units->GetSquadUnitsOfPlayerView(FRTSMatchSlots::Soviet), Door, HoldRadiusCm)
		|| GetHasUnitNear(Units->GetTanksOfPlayerView(FRTSMatchSlots::Soviet), Door, HoldRadiusCm);
	return Sight;
}

ASquadController* CoopParisMetroPlace::Spawn(UWorld& World, UClass& SquadClass, const FVector& Door,
                                             const FRotator& Facing, const uint8 Player,
                                             const TArray<TWeakObjectPtr<ASquadController>>& Others)
{
	using namespace CoopParisMetroPlacePrivate;
	const auto GetIsFree = [&Others](const FVector& Spot)
	{
		return not Others.ContainsByPredicate([&Spot](const TWeakObjectPtr<ASquadController>& Other)
		{
			return Other.IsValid() && FVector::Dist2D(Other->GetActorLocation(), Spot) < SquadDistanceCm;
		});
	};
	constexpr bool bIsOnFoot = true;
	// Who freed them stands at the door, so a way to the door leads out.
	FCoopParisSetDown Ground(World, bIsOnFoot, Door);
	const auto GetIsFreeWithWay = [&GetIsFree, &Ground](const FVector& Place)
	{
		return GetIsFree(Place) && Ground.Check(Place).IsSet();
	};
	FVector Spot = Door;
	// Without such ground any clear place will do: the players have earned the squad.
	if (not FBuildingFreeDropSpots::FindBuildingFreeSpot(&World, Door, ClearanceCm, GetIsFreeWithWay, Spot)
		&& not FBuildingFreeDropSpots::FindBuildingFreeSpot(&World, Door, ClearanceCm, GetIsFree, Spot))
	{
		return nullptr;
	}
	ASquadController* const Squad = Cast<ASquadController>(FRTSUnitOwnerSpawning::SpawnUnitForPlayer(
		World, &SquadClass, FTransform(Facing, Spot), Player));
	if (not IsValid(Squad))
	{
		return nullptr;
	}
	if (FRTSPlayers::GetOwningPlayerOfActor(Squad) != Player)
	{
		RTSFunctionLibrary::ReportError(TEXT("Coop Paris: a rescued squad came out for the wrong player."));
	}
	return Squad;
}

bool CoopParisMetroPlace::GetIsAlive(const TWeakObjectPtr<ASquadController>& Squad)
{
	const ASquadController* const Living = Squad.Get();
	if (not IsValid(Living))
	{
		return false;
	}
	return not Living->GetIsSquadFullyLoaded() || Living->GetSquadUnitsForNetRoster().ContainsByPredicate(
		[](ASquadUnit* const Soldier) { return RTSFunctionLibrary::RTSIsValid(Soldier); });
}
