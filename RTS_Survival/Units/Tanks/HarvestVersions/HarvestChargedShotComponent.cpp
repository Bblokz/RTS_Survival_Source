// Copyright (C) Bas Blokzijl - All rights reserved.

#include "HarvestChargedShotComponent.h"

#include "RTS_Survival/Weapons/Turret/CPPTurretsMaster.h"

void UHarvestChargedShotComponent::ExecuteAttachedWeaponAbility(const FVector& TargetLocation)
{
	if (ACPPTurretsMaster* const Turret = FindChargedTurret())
	{
		Turret->FireChargedShot(TargetLocation);
	}
}

float UHarvestChargedShotComponent::GetAttachedWeaponAbilityRange() const
{
	const ACPPTurretsMaster* const Turret = FindChargedTurret();
	return Turret ? Turret->GetChargedShotRange() : 0.f;
}

ACPPTurretsMaster* UHarvestChargedShotComponent::FindChargedTurret() const
{
	const AActor* const Owner = GetOwner();
	if (not IsValid(Owner))
	{
		return nullptr;
	}
	TArray<AActor*> Children;
	Owner->GetAllChildActors(Children);
	for (AActor* const Child : Children)
	{
		ACPPTurretsMaster* const Turret = Cast<ACPPTurretsMaster>(Child);
		if (IsValid(Turret) && (Turret->GetHasChargedShot() || Turret->GetChargedShotRange() > 0.f))
		{
			return Turret;
		}
	}
	return nullptr;
}
