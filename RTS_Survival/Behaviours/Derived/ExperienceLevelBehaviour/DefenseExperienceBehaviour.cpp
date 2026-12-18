// Copyright (C) Bas Blokzijl - All rights reserved.

#include "DefenseExperienceBehaviour.h"

#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Weapons/Turret/CPPTurretsMaster.h"

namespace DefenseExperienceBehaviourConstants
{
	// "Steady crew" (picked 2026-12-16). Reload is a time, so a faster reload is a multiplier below one.
	constexpr float LevelOneReloadTimeMultiplier = 0.9f;
	constexpr float LevelTwoAccuracyMultiplier = 1.15f;
	constexpr float LevelThreeHealthMultiplier = 1.15f;
	constexpr float LevelThreeTurretTraverseMultiplier = 1.2f;
}

UDefenseExperienceBehaviour::UDefenseExperienceBehaviour()
{
	// Each level is its own class and is added once, like the tank and infantry veterancy Blueprints.
	BehaviourLifeTime = EBehaviourLifeTime::Permanent;
	BehaviourStackRule = EBehaviourStackRule::Exclusive;
	M_BuffType = EBuffDebuffType::Buff;
}

void UDefenseExperienceBehaviour::OnAdded(AActor* BehaviourOwner)
{
	ApplyTurretRotationSpeedMultiplier();
	Super::OnAdded(BehaviourOwner);
}

void UDefenseExperienceBehaviour::OnRemoved(AActor* BehaviourOwner)
{
	RestoreTurretRotationSpeedMultiplier();
	Super::OnRemoved(BehaviourOwner);
}

void UDefenseExperienceBehaviour::ApplyTurretRotationSpeedMultiplier()
{
	if (FMath::IsNearlyEqual(TurretRotationSpeedMultiplier, 1.f))
	{
		return;
	}
	const ABuildingExpansion* const BuildingExpansion = Cast<ABuildingExpansion>(GetOwningActor());
	if (not IsValid(BuildingExpansion))
	{
		return;
	}
	for (ACPPTurretsMaster* const Turret : BuildingExpansion->GetTurrets())
	{
		if (not IsValid(Turret) || M_BaseRotationSpeedByTurret.Contains(Turret))
		{
			continue;
		}
		const float BaseRotationSpeed = Turret->GetBaseTurretRotationSpeed();
		M_BaseRotationSpeedByTurret.Add(Turret, BaseRotationSpeed);
		Turret->SetTurretRotationSpeed(BaseRotationSpeed * TurretRotationSpeedMultiplier);
	}
}

void UDefenseExperienceBehaviour::RestoreTurretRotationSpeedMultiplier()
{
	for (const TPair<TWeakObjectPtr<ACPPTurretsMaster>, float>& TurretAndSpeed : M_BaseRotationSpeedByTurret)
	{
		if (ACPPTurretsMaster* const Turret = TurretAndSpeed.Key.Get())
		{
			Turret->SetTurretRotationSpeed(TurretAndSpeed.Value);
		}
	}
	M_BaseRotationSpeedByTurret.Empty();
}

UDefenseExperienceLvl1Behaviour::UDefenseExperienceLvl1Behaviour()
{
	BehaviourWeaponMultipliers.ReloadSpeedMlt = DefenseExperienceBehaviourConstants::LevelOneReloadTimeMultiplier;
	BehaviourIcon = EBehaviourIcon::TankVeterancy1;
	M_TitleText = TEXT("Steady Crew I");
	M_DisplayText = TEXT("The crew reloads 10% faster.");
}

UDefenseExperienceLvl2Behaviour::UDefenseExperienceLvl2Behaviour()
{
	BehaviourWeaponMultipliers.AccuracyMlt = DefenseExperienceBehaviourConstants::LevelTwoAccuracyMultiplier;
	BehaviourIcon = EBehaviourIcon::TankVeterancy2;
	M_TitleText = TEXT("Steady Crew II");
	M_DisplayText = TEXT("The crew fires 15% more accurately.");
}

UDefenseExperienceLvl3Behaviour::UDefenseExperienceLvl3Behaviour()
{
	HealthMultiplier = DefenseExperienceBehaviourConstants::LevelThreeHealthMultiplier;
	TurretRotationSpeedMultiplier = DefenseExperienceBehaviourConstants::LevelThreeTurretTraverseMultiplier;
	BehaviourIcon = EBehaviourIcon::TankVeterancy3;
	M_TitleText = TEXT("Steady Crew III");
	M_DisplayText = TEXT("15% more health and the gun traverses 20% faster.");
}
