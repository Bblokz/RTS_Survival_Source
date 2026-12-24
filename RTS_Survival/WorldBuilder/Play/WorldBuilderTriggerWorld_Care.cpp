// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderTriggerWorld.h"

#include "Engine/World.h"
#include "RTS_Survival/Behaviours/BehaviourComp.h"
#include "RTS_Survival/Enemy/FreezeStrike/BehVehicleFrozen.h"
#include "RTS_Survival/RTSComponents/ArmorCalculationComponent/VehicleModules/VehicleModuleBalance.h"
#include "RTS_Survival/RTSComponents/ExperienceComponent/ExperienceComponent.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "WorldBuilderMissionSubsystem.h"

// Ranks, repairs and stops for units that are on the map.

namespace WorldBuilderCarePrivate
{
	// A force can still be on its way when its rank comes, longest when a plane brings it.
	constexpr double FirstUnitSeconds = 120.0;

	/** @return False when the unit is still loading, so its rank has to wait. */
	bool TryPromote(AActor& Unit, const int32 Rank)
	{
		const ASquadController* const Squad = Cast<ASquadController>(&Unit);
		if (IsValid(Squad) && not Squad->GetIsSquadFullyLoaded())
		{
			return false;
		}
		URTSExperienceComp* const Experience = Unit.FindComponentByClass<URTSExperienceComp>();
		if (not IsValid(Experience))
		{
			// Something without ranks, such as a base building.
			return true;
		}
		const int32 Highest = FMath::Min(Rank, Experience->GetLevelCount()) - 1;
		if (Highest < 0)
		{
			return false;
		}
		// Does nothing for a unit that has the rank already.
		Experience->GrantLevelsUpTo(Highest);
		return true;
	}

	void HealUpTo(AActor* const Actor, const int32 Percent)
	{
		constexpr float WholePercent = 100.f;
		UHealthComponent* const Health = RTSFunctionLibrary::RTSIsValid(Actor) ? Actor->FindComponentByClass<UHealthComponent>() : nullptr;
		if (not IsValid(Health))
		{
			return;
		}
		const float Missing = FMath::Max(0.f, Health->GetMaxHealth() * Percent / WholePercent - Health->GetCurrentHealth());
		if (Percent >= WholePercent && Health->GetHasDamageToRepair())
		{
			// Broken tracks, guns and engines need more work after the hull is whole; twice that leaves no rest.
			(void)Health->Heal(Missing + 2.f * VehicleModuleBalance::FullModuleServiceWork);
			return;
		}
		if (Missing > 0.f)
		{
			// Whether that was all of it is up to the action.
			(void)Health->Heal(Missing);
		}
	}

	bool GetIsFrozen(const UBehaviourComp& Behaviours)
	{
		return Behaviours.GetBehaviours().ContainsByPredicate([](const UBehaviour* const Each)
		{
			return IsValid(Each) && Each->IsA<UBehVehicleFrozen>();
		});
	}

	/** @return Whether the actor is a vehicle that can drive: no soldier, and no base building that has unfolded. */
	bool GetIsVehicle(AActor* const Actor)
	{
		const ANomadicVehicle* const Truck = Cast<ANomadicVehicle>(Actor);
		return RTSFunctionLibrary::RTSIsValid(Actor) && Actor->IsA<ATankMaster>() && (not IsValid(Truck) || Truck->GetIsInTruckMode());
	}
}

void FWorldBuilderTriggerWorld::PromoteTarget(const int32 Key, const int32 Rank)
{
	FPromotion Promotion;
	Promotion.TargetKey = Key;
	Promotion.Rank = Rank;
	Promotion.EndSeconds = M_Mission.GetWorld()->GetTimeSeconds() + WorldBuilderCarePrivate::FirstUnitSeconds;
	M_Promotions.Add(Promotion);
	AdvancePromotions();
}

void FWorldBuilderTriggerWorld::AdvancePromotions()
{
	const double Seconds = M_Mission.GetWorld()->GetTimeSeconds();
	for (FPromotion& Promotion : M_Promotions)
	{
		for (AActor* const Unit : M_Mission.GetActors(Promotion.TargetKey))
		{
			if (not RTSFunctionLibrary::RTSIsValid(Unit) || not WorldBuilderCarePrivate::TryPromote(*Unit, Promotion.Rank)
				|| Promotion.bHasUnits)
			{
				continue;
			}
			// The first one is there; the others of a force come soon after it.
			Promotion.bHasUnits = true;
			Promotion.EndSeconds = Seconds + FWorldBuilderWaitingAttack::LastUnitSeconds;
		}
	}
	M_Promotions.RemoveAll([Seconds](const FPromotion& Promotion) { return Seconds >= Promotion.EndSeconds; });
}

void FWorldBuilderTriggerWorld::RepairTarget(const int32 Key, const int32 Percent) const
{
	for (AActor* const Actor : M_Mission.GetActors(Key))
	{
		ASquadController* const Squad = Cast<ASquadController>(Actor);
		if (not IsValid(Squad))
		{
			WorldBuilderCarePrivate::HealUpTo(Actor, Percent);
			continue;
		}
		// The squad itself has no health.
		for (ASquadUnit* const Soldier : Squad->GetSquadUnitsChecked())
		{
			WorldBuilderCarePrivate::HealUpTo(Soldier, Percent);
		}
	}
}

void FWorldBuilderTriggerWorld::StopTarget(const int32 Key, const float Seconds)
{
	M_Stops.Add({Key, M_Mission.GetWorld()->GetTimeSeconds() + Seconds});
	AdvanceStops();
}

void FWorldBuilderTriggerWorld::AdvanceStops()
{
	const double Now = M_Mission.GetWorld()->GetTimeSeconds();
	M_Stops.RemoveAll([Now](const FStop& Stop) { return Now >= Stop.EndSeconds; });
	for (const FStop& Stop : M_Stops)
	{
		for (AActor* const Actor : M_Mission.GetActors(Stop.TargetKey))
		{
			UBehaviourComp* const Behaviours = WorldBuilderCarePrivate::GetIsVehicle(Actor)
				                                   ? Actor->FindComponentByClass<UBehaviourComp>()
				                                   : nullptr;
			if (IsValid(Behaviours) && not WorldBuilderCarePrivate::GetIsFrozen(*Behaviours))
			{
				// What the freeze strike does to a vehicle; orders wait until it is over.
				Behaviours->AddBehaviourWithDuration(UBehVehicleFrozen::StaticClass(), static_cast<float>(Stop.EndSeconds - Now));
			}
		}
	}
}
