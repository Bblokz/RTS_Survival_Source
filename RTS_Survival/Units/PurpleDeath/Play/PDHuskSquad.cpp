// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDHuskSquad.h"

#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"

void APDHuskSquad::PostInitializeComponents()
{
	Super::PostInitializeComponents();
	if (IsValid(RTSComponent))
	{
		// The construction script of the copied squad Blueprint writes the type of the squad it was copied from.
		RTSComponent->SetUnitSubtype(ENomadicSubtype::Nomadic_None, ETankSubtype::Tank_None,
		                             ESquadSubtype::Squad_PD_HuskSquad);
	}
}

void APDHuskSquad::BeginPlay()
{
	SetAutomaticCoverBlocked(true);
	Super::BeginPlay();
}
