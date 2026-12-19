// Copyright (C) Bas Blokzijl - All rights reserved.


#include "CPPMonstersMaster.h"
#include "RTS_Survival/Game/Net/Events/RTSNetEventNotes.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"

ACPPMonstersMaster::ACPPMonstersMaster(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{}

void ACPPMonstersMaster::UnitDies(const ERTSDeathType DeathType)
{
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		return;
	}
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetHostEvents::Enabled(GetWorld()))
	{
		FRTSNetDeathLook Look;
		Look.Flags = uint8(DeathType);
		FRTSNetEventNotes::NoteDeath(*this, Look);
	}
	UnitDiesBP();
	HealthComponent->MakeHealthBarInvisible();
}
