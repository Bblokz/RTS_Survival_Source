// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CryoChill.h"

#include "BehSquadChilled.h"
#include "BehVehicleChilled.h"
#include "RTS_Survival/Behaviours/BehaviourComp.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"

namespace CryoChillPrivate
{
	constexpr float NoBonus = 1.f;

	UBehaviourComp* FindSquadBehaviours(const AActor& HitActor)
	{
		const ASquadUnit* const Soldier = Cast<ASquadUnit>(&HitActor);
		if (not IsValid(Soldier) || not Soldier->GetHasSquadController())
		{
			return nullptr;
		}
		const ASquadController* const Squad = Soldier->GetSquadControllerChecked();
		// A squad still loading or under parachutes has no walk speed to change yet.
		if (not IsValid(Squad) || Squad->GetIsInParachuteDrop() || not Squad->GetIsSquadFullyLoadedAndInitialized())
		{
			return nullptr;
		}
		return Squad->GetBehaviourComponentOfSquad();
	}
}

void FCryoChill::ApplyToActor(AActor* HitActor, const FCryoChillSettings& Settings)
{
	if (not Settings.GetIsActive() || not IsValid(HitActor))
	{
		return;
	}
	if (HitActor->IsA<ATankMaster>())
	{
		UBehaviourComp* const VehicleBehaviours = HitActor->FindComponentByClass<UBehaviourComp>();
		if (not IsValid(VehicleBehaviours))
		{
			return;
		}
		const float SpeedMlt = Settings.VehicleSpeedMlt;
		VehicleBehaviours->AddBehaviourWithDurationConfigured(
			UBehVehicleChilled::StaticClass(), Settings.ChillSeconds, [SpeedMlt](UBehaviour& NewBehaviour)
			{
				CastChecked<UBehVehicleChilled>(&NewBehaviour)->SetSpeedMultiplier(SpeedMlt);
			});
		return;
	}
	if (UBehaviourComp* const SquadBehaviours = CryoChillPrivate::FindSquadBehaviours(*HitActor))
	{
		SquadBehaviours->AddBehaviourWithDuration(UBehSquadChilled::StaticClass(), Settings.ChillSeconds);
	}
}

bool FCryoChill::GetIsBrittle(const AActor* Target)
{
	if (not IsValid(Target))
	{
		return false;
	}
	const UBehaviourComp* const Behaviours = Target->FindComponentByClass<UBehaviourComp>();
	return IsValid(Behaviours) && IsValid(Behaviours->GetBehaviourByClass(UBehVehicleChilled::StaticClass()));
}

float FCryoChill::GetPenetrationDamageMlt(const AActor* Target, const float WeaponBrittleDamageMlt)
{
	// Ordinary guns stop here, so their hits never search the target's behaviours.
	if (WeaponBrittleDamageMlt <= CryoChillPrivate::NoBonus || not GetIsBrittle(Target))
	{
		return CryoChillPrivate::NoBonus;
	}
	return WeaponBrittleDamageMlt;
}
