// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Units/TeamWeapons/TeamWeapon.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/DigInComponent/DigInWall/DigInWall.h"
#include "RTS_Survival/Enemy/FreezeStrike/ColdMortar/ColdMortarBattery.h"
#include "RTS_Survival/Monsters/CPPMonstersMaster.h"
#include "RTS_Survival/Units/Tanks/TrackedTank/TrackedTankMaster.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Game/Net/Events/RTSNetClientDeaths.h"

void ATeamWeapon::NetCopy_PlayDeath(const FRTSNetDeathLook&, float)
{
	SetUnitDying();
	if (GetIsValidHealthComponent())
	{
		M_HealthComponent->MakeHealthBarInvisible();
	}
	if (bM_IsSwallowed)
	{
		EndSwallowedActor();
		return;
	}
	// The pit has its own removal. Do not call the crew controller on a puppet.
	BP_OnUnitDies();
}

void ADigInWall::NetCopy_PlayDeath(const FRTSNetDeathLook&, float)
{
	SetUnitDying();
	DestroyProgressBar();
	BP_OnUnitDies();
}

void AColdMortarBattery::NetCopy_PlayDeath(const FRTSNetDeathLook&, float)
{
	SetUnitDying();
	if (GetIsValidHealthComponent())
	{
		HealthComponent->HideHealthBar();
	}
	UnitDies_SwapToWreck();
}

void ACPPMonstersMaster::NetCopy_PlayDeath(const FRTSNetDeathLook&, float)
{
	SetUnitDying();
	if (GetIsValidHealthComponent())
	{
		HealthComponent->MakeHealthBarInvisible();
	}
	UnitDiesBP();
}

void ATrackedTankMaster::NetCopy_PlayDeath(const FRTSNetDeathLook& Look, const float LateSeconds)
{
	NetCopy_ApplyDigIn(0);
	SetChassisAnchored(false);
	Super::NetCopy_PlayDeath(Look, LateSeconds);
}

void ANomadicVehicle::NetCopy_PlayDeath(const FRTSNetDeathLook& Look, const float LateSeconds)
{
	DestroyStaticPreviewMesh();
	DestroyAllBuildingAttachments();
	Super::NetCopy_PlayDeath(Look, LateSeconds);
}
