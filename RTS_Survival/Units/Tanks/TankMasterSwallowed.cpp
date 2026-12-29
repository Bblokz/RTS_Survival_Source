// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Units/Tanks/TankMaster.h"

#include "Components/PrimitiveComponent.h"
#include "RTS_Survival/Game/Net/Events/RTSNetClientDeaths.h"
#include "RTS_Survival/Game/Net/Events/RTSNetEventNotes.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Audio/RTSVoiceLines/RTSVoicelines.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PlayerAudioController/PlayerAudioController.h"
#include "RTS_Survival/RTSComponents/SelectionComponent.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

// A vehicle the Purple Death takes: it stands still, sinks, and is gone without an explosion or a wreck.

void ATankMaster::BeginSwallowed()
{
	if (bM_IsSwallowed || not IsUnitAlive())
	{
		return;
	}
	bM_IsSwallowed = true;
	SetActorEnableCollision(false);
	AcquireMountedWeaponLock(this);
	if (IsValid(PlayerController))
	{
		PlayerController->RemovePawnFromSelectionAndUpdateUI(this);
	}
	if (IsValid(SelectionComponent))
	{
		SelectionComponent->SetCanBeSelected(false);
	}
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		return;
	}
	CleanupTowRelationshipsOnDeath();
	(void)StopCommand();
	if (UCommandData* const CommandData = GetIsValidCommandData())
	{
		CommandData->BeginCommandExecutionHold(this);
	}
	constexpr float NoMovement = 0.f;
	SetMobilityRestriction(this, NoMovement, NoMovement, NoMovement);
	if (UPrimitiveComponent* const Hull = Cast<UPrimitiveComponent>(GetRootComponent()))
	{
		Hull->SetSimulatePhysics(false);
	}
}

void ATankMaster::DieSwallowed()
{
	if (not IsUnitAlive() || FRTSNetRole::GetIsConnectedClient(*this))
	{
		return;
	}
	BeginSwallowed();
	UnitDies(ERTSDeathType::Scavenging);
}

bool ATankMaster::GetIsSilentDeath() const
{
	if (not bM_IsSwallowed)
	{
		return false;
	}
	const ACPPController* const Player = FRTS_Statics::GetRTSController(this);
	const UPlayerAudioController* const Radio = IsValid(Player) ? Player->GetPlayerAudioController() : nullptr;
	return not IsValid(Radio) || not Radio->GetHasVoiceLine(this, ERTSVoiceLine::UnitDies);
}

void ATankMaster::EndSwallowedActor()
{
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		FRTSNetClientDeaths::EndActor(*this);
		return;
	}
	FRTSNetEventNotes::DestroyOrLinger(*this);
}
