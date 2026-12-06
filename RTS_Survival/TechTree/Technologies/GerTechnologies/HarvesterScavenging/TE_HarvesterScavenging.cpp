// Copyright (C) Bas Blokzijl - All rights reserved.

#include "TE_HarvesterScavenging.h"

#include "RTS_Survival/Resources/Harvester/HarvesterScavenge/HarvesterScavengeComponent.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"

UTE_HarvesterScavenging::UTE_HarvesterScavenging()
{
	Technology = ETechnology::Tech_HarvesterScavenging;
	TanksToApplyTo = GetHarvesterSubtypes();
}

TArray<ETankSubtype> UTE_HarvesterScavenging::GetHarvesterSubtypes()
{
	return {
		ETankSubtype::Tank_PzI_Harvester,
		ETankSubtype::Tank_PzIV_Harvester,
	};
}

void UTE_HarvesterScavenging::ApplyOnTank_Internal(ATankMaster* Tank)
{
	UHarvesterScavengeComponent* const ScavengeComponent = UHarvesterScavengeComponent::FindOrCreate(Tank);
	if (not IsValid(ScavengeComponent))
	{
		return;
	}
	ScavengeComponent->EnableScavenging();
}
