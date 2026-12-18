// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Environment/Wanderer/Wanderer.h"
#include "RTS_Survival/Environment/DestructableEnvActor/WallGate/WallGate.h"
#include "RTS_Survival/Environment/DestructableEnvActor/GarrisonableBuilding/GarrisonableBuilding.h"
#include "RTS_Survival/Environment/BuriedVehicle/BuriedVehicleSite.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"

void AWanderer::NetCopy_PrepareDeath()
{
	PlayCorpsePresentation();
}

void AWallGate::NetCopy_PrepareDeath()
{
	StopGateOnDeath();
}

void AGarrisonableBuilding::NetCopy_PrepareDeath()
{
	if (not EnsureHealthComponentIsValid())
	{
		return;
	}
	HealthComponent->HideHealthBar();
}

void ABuriedVehicleSite::NetCopy_PrepareDeath()
{
	HideBuriedParts();
}
