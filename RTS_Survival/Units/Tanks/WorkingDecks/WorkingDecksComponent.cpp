// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorkingDecksComponent.h"

#include "Components/ChildActorComponent.h"
#include "Engine/World.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Units/Tanks/TrackedTank/TrackedTankMaster.h"
#include "RTS_Survival/Weapons/Turret/CPPTurretsMaster.h"
#include "TimerManager.h"

namespace WorkingDecksConstants
{
	constexpr float CheckInterval = 0.25f;
	// cm/s; the vehicle rocks on its suspension when the mortar fires.
	constexpr float StandingSpeed = 25.f;
	constexpr float OpenSeconds = 2.f;
	constexpr float FoldSeconds = 1.6f;
}

UWorkingDecksComponent::UWorkingDecksComponent()
{
	M_Trigger = EFoldingWingTrigger::External;
	M_SwingOutSeconds = WorkingDecksConstants::OpenSeconds;
	M_SwingInSeconds = WorkingDecksConstants::FoldSeconds;
}

void UWorkingDecksComponent::BeginPlay()
{
	Super::BeginPlay();
	UWorld* const World = GetWorld();
	if (not IsValid(World) || not IsValid(GetTank()) || FRTSNetRole::GetIsConnectedClient(World))
	{
		return;
	}
	World->GetTimerManager().SetTimer(
		M_CheckTimer, this, &UWorkingDecksComponent::CheckWork, WorkingDecksConstants::CheckInterval, true);
}

void UWorkingDecksComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* const World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_CheckTimer);
	}
	Super::EndPlay(EndPlayReason);
}

const ACPPTurretsMaster* UWorkingDecksComponent::FindMortarTurret() const
{
	const UChildActorComponent* const Mount = GetTank()->FindComponentByTag<UChildActorComponent>(M_MortarTag);
	return IsValid(Mount) ? Cast<ACPPTurretsMaster>(Mount->GetChildActor()) : nullptr;
}

void UWorkingDecksComponent::OnMortarFired()
{
	M_SecondsOfWorkLeft = M_StayOpenSeconds;
}

void UWorkingDecksComponent::CheckWork()
{
	using namespace WorkingDecksConstants;
	ATrackedTankMaster* const Tank = GetTank();
	if (not IsValid(Tank) || not Tank->IsUnitAlive())
	{
		return;
	}
	const bool bIsStanding = M_VehicleStandStill.Update(*Tank, CheckInterval, StandingSpeed) > 0.f;
	const ACPPTurretsMaster* const Mortar = FindMortarTurret();
	if (IsValid(Mortar) && IsValid(Mortar->GetCurrentTargetActor()))
	{
		M_SecondsOfWorkLeft = M_StayOpenSeconds;
	}
	M_SecondsOfWorkLeft = FMath::Max(0.f, M_SecondsOfWorkLeft - CheckInterval);
	SetDeployed(bIsStanding && M_SecondsOfWorkLeft > 0.f);
}
