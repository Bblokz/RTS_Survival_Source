// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Units/TeamWeapons/TeamWeapon.h"

#include "RTS_Survival/Game/Net/Events/RTSNetClientDeaths.h"
#include "RTS_Survival/Game/Net/Events/RTSNetEventNotes.h"
#include "RTS_Survival/Game/Net/Events/RTSNetHostEvents.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/Units/RTSDeathType/RTSDeathType.h"
#include "RTS_Survival/Units/TeamWeapons/DigIn/TeamWeaponDigInComponent.h"
#include "RTS_Survival/Units/TeamWeapons/TeamWeaponController.h"

// A gun the Purple Death takes: the crew lets go of it, it sinks, and it is gone without a wreck.

void ATeamWeapon::BeginSwallowed()
{
	if (bM_IsSwallowed || not IsUnitAlive())
	{
		return;
	}
	// Set first: from now on nobody can man the gun, although its crew leaves it here.
	bM_IsSwallowed = true;
	SetActorEnableCollision(false);
	if (IsValid(M_HealthComponent))
	{
		M_HealthComponent->MakeHealthBarInvisible();
	}
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		return;
	}
	if (M_TeamWeaponController.IsValid())
	{
		M_TeamWeaponController->OnControlledTeamWeaponDied();
	}
	DisableTurret();
	// The mark of an abandoned gun invites a new crew.
	M_TeamWeaponDecalManager.DestroyDecal(this);
}

void ATeamWeapon::DieSwallowed()
{
	if (not IsUnitAlive() || FRTSNetRole::GetIsConnectedClient(*this))
	{
		return;
	}
	BeginSwallowed();
	// Not UnitDies: that one asks for the crew and reports an error without it, and nobody mans a swallowed gun.
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetHostEvents::Enabled(GetWorld()))
	{
		FRTSNetDeathLook Look;
		Look.Flags = uint8(ERTSDeathType::Scavenging);
		FRTSNetEventNotes::NoteDeath(*this, Look);
	}
	if (IsValid(M_DigInComponent))
	{
		M_DigInComponent->RemoveDigIn();
	}
	SetUnitDying();
	OnUnitDies.Broadcast();
	EndSwallowedActor();
}

void ATeamWeapon::EndSwallowedActor()
{
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		FRTSNetClientDeaths::EndActor(*this);
		return;
	}
	FRTSNetEventNotes::DestroyOrLinger(*this);
}
