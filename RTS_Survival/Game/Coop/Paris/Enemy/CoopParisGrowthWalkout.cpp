// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CoopParisGrowthWalkout.h"

#include "RTS_Survival/Game/Coop/Paris/CoopParisEngine.h"

#include "AI/Navigation/NavigationTypes.h"
#include "Sound/SoundAttenuation.h"
#include "CoopParisCrownKeeper.h"
#include "CoopParisEnemyController.h"
#include "CoopParisSovietUnits.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyDirectControlComponent/EnemyDirectControlComponent.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyFormationController/EnemyFormationController.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishUnitOrders.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathDevour.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathGrowthSubsystem.h"

namespace CoopParisGrowthWalkoutPrivate
{
	constexpr double RestSeconds = 15.0;
	// Each order searches the navmesh, so a crowd leaves over a few seconds.
	constexpr int32 MostOrdersPerStep = 6;
	constexpr int32 MostPlacesPerUnit = 4;
	constexpr double PlaceExtentCm = 600.0;
	// From 0.6 on the growth slows a vehicle down, so it has to set out before.
	constexpr float LeavesAtClockShare = 0.4f;

	/** Units that march in a formation or drive back to repair; an order from here would confuse both. */
	TSet<const AActor*> ListUnitsWithOtherOrders(const ACoopParisEnemyController& Controller)
	{
		TSet<const AActor*> Result;
		if (const UEnemyFormationController* const Formations = Controller.GetEnemyFormationController())
		{
			TArray<FFormationData> Active;
			Formations->GetActiveFormationData(Active);
			for (const FFormationData& Formation : Active)
			{
				Algo::Transform(Formation.FormationUnits, Result, [](const FFormationUnitData& Data)
				{
					return Cast<AActor>(Data.Unit.GetObject());
				});
			}
		}
		if (const UEnemyDirectControlComponent* const Pool = Controller.GetEnemyDirectControlComponent())
		{
			Algo::Transform(Pool->GetRetreatGroupUnitsToExclude(), Result, [](const TWeakObjectPtr<AActor>& Unit)
			{
				return Unit.Get();
			});
		}
		return Result;
	}
}

void FCoopParisGrowthWalkout::Step(const ACoopParisEnemyController& Controller, const UCoopParisCrownKeeper& Keeper,
	const uint8 Nests, const FCoopParisEnemyPlaces& Places)
{
	using namespace CoopParisGrowthWalkoutPrivate;
	const UPurpleDeathGrowthSubsystem* const Growth = Controller.GetWorld()->GetSubsystem<UPurpleDeathGrowthSubsystem>();
	if (not IsValid(Growth))
	{
		return;
	}
	const double Now = Controller.GetWorld()->GetTimeSeconds();
	for (auto It = M_RestUntil.CreateIterator(); It; ++It)
	{
		if (Now >= It.Value() || not It.Key().IsValid())
		{
			It.RemoveCurrent();
		}
	}
	TArray<AActor*> Standing;
	TArray<AActor*> NearlyTaken;
	for (AActor* const Unit : CoopParisSovietUnits::ListMobile(Controller, Controller.GetControlledPlayer()))
	{
		if (GetIsNearlyTaken(*Unit) && SkirmishUnitOrders::GetIsCombatUnit(*Unit) && not M_RestUntil.Contains(Unit))
		{
			NearlyTaken.Add(Unit);
			continue;
		}
		if (SkirmishUnitOrders::GetIsCombatUnit(*Unit) && CoopParisSovietUnits::GetIsIdle(*Unit)
			&& not M_RestUntil.Contains(Unit) && not Keeper.GetIsFightingForCrown(*Unit)
			&& Growth->IsCovered(SkirmishUnitOrders::GetUnitLocation(*Unit)))
		{
			Standing.Add(Unit);
		}
	}
	int32 Orders = 0;
	for (AActor* const Unit : NearlyTaken)
	{
		if (Orders >= MostOrdersPerStep)
		{
			return;
		}
		++Orders;
		const bool bWalksOut = TryWalkOut(*Unit, *Growth, Nests, Places);
		M_RestUntil.Add(Unit, Now + RestSeconds);
		UE_LOG(LogTemp, Display, TEXT("RTS_PARIS walk_out %s share=%.2f ordered=%d"), *Unit->GetName(),
		       FPurpleDeathDevour::GetClockShare(*Unit), bWalksOut ? 1 : 0);
	}
	if (Standing.IsEmpty())
	{
		return;
	}
	const TSet<const AActor*> Others = ListUnitsWithOtherOrders(Controller);
	for (AActor* const Unit : Standing)
	{
		if (Orders >= MostOrdersPerStep)
		{
			return;
		}
		if (Others.Contains(Unit))
		{
			continue;
		}
		++Orders;
		TryWalkOut(*Unit, *Growth, Nests, Places);
		M_RestUntil.Add(Unit, Now + RestSeconds);
	}
}

bool FCoopParisGrowthWalkout::GetIsNearlyTaken(const AActor& Unit)
{
	return FPurpleDeathDevour::GetClockShare(Unit) >= CoopParisGrowthWalkoutPrivate::LeavesAtClockShare;
}

bool FCoopParisGrowthWalkout::TryWalkOut(AActor& Unit, const UPurpleDeathGrowthSubsystem& Growth, const uint8 Nests,
	const FCoopParisEnemyPlaces& Places) const
{
	using namespace CoopParisGrowthWalkoutPrivate;
	int32 Tries = 0;
	for (const FVector& Place : FCoopParisEnemyPlan::ListWaysOut(SkirmishUnitOrders::GetUnitLocation(Unit), Nests, Places))
	{
		if (Growth.IsCoveredSoon(Place, CoopParisSovietUnits::SafeGroundSeconds))
		{
			continue;
		}
		if (SkirmishUnitOrders::IssueMove(Unit, Place, PlaceExtentCm) == ESkirmishOrderResult::Issued)
		{
			return true;
		}
		if (++Tries >= MostPlacesPerUnit)
		{
			break;
		}
	}
	return SkirmishUnitOrders::IssueMove(Unit, Places.Base, PlaceExtentCm) == ESkirmishOrderResult::Issued;
}
