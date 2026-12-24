// Copyright (C) Bas Blokzijl - All rights reserved.

#include "VehicleStarterTowComponent.h"

#include "Engine/World.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Units/TeamWeapons/TeamWeaponController.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "TimerManager.h"

namespace StarterTowConstants
{
	constexpr float StepSeconds = 0.25f;
	// 15 s after the squad appeared; a gun that is not loaded by then has another fault.
	constexpr int32 MaxHookAttempts = 60;
	constexpr float SpawnBehindVehicleCm = 700.f;
}

UVehicleStarterTowComponent::UVehicleStarterTowComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UVehicleStarterTowComponent::BeginPlay()
{
	Super::BeginPlay();
	UWorld* World = GetWorld();
	// The menu shows vehicles too, without the game's own controller: no gun is given out there.
	if (not IsValid(World) || FRTSNetRole::GetIsConnectedClient(*this)
		|| not IsValid(Cast<ACPPController>(World->GetFirstPlayerController())))
	{
		return;
	}
	if (M_SquadToTow == ESquadSubtype::Squad_None)
	{
		RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(this, "M_SquadToTow", "BeginPlay", GetOwner());
		return;
	}
	World->GetTimerManager().SetTimer(M_StepTimer, this, &UVehicleStarterTowComponent::StepStarterTow,
	                                  StarterTowConstants::StepSeconds, true);
}

void UVehicleStarterTowComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// A squad that already stands on the ground stays there, crewed and packed.
	Stop();
	Super::EndPlay(EndPlayReason);
}

void UVehicleStarterTowComponent::StepStarterTow()
{
	ATankMaster* Vehicle = Cast<ATankMaster>(GetOwner());
	if (not IsValid(Vehicle) || not Vehicle->IsUnitAlive())
	{
		Stop();
		return;
	}
	if (not GetIsVehicleInPlay(*Vehicle))
	{
		return;
	}
	if (not bM_HasAskedForSquad)
	{
		RequestSquad(*Vehicle);
		return;
	}
	TryHookGun(*Vehicle);
}

bool UVehicleStarterTowComponent::GetIsVehicleInPlay(ATankMaster& Vehicle) const
{
	// A vehicle in training has its collision off; one under an aircraft or parachute is attached to it.
	const URTSComponent* RTSComponent = Vehicle.GetRTSComponent();
	return IsValid(RTSComponent) && RTSComponent->GetOwningPlayer() != 0 && Vehicle.GetActorEnableCollision()
		&& Vehicle.GetAttachParentActor() == nullptr;
}

void UVehicleStarterTowComponent::RequestSquad(const ATankMaster& Vehicle)
{
	ARTSAsyncSpawner* Spawner = FRTS_Statics::GetAsyncSpawner(this);
	if (not IsValid(Spawner))
	{
		return;
	}
	bM_HasAskedForSquad = true;
	const int32 OwningPlayer = Vehicle.GetRTSComponent()->GetOwningPlayer();
	const FTrainingOption Option(EAllUnitType::UNType_Squad, static_cast<uint8>(M_SquadToTow));
	const FVector Location = Vehicle.GetActorLocation()
		- Vehicle.GetActorForwardVector().GetSafeNormal2D() * StarterTowConstants::SpawnBehindVehicleCm;
	const TWeakObjectPtr<UVehicleStarterTowComponent> WeakThis(this);
	const bool bIsQueued = Spawner->AsyncSpawnOptionForPlayer(
		OwningPlayer, Option, Location, WeakThis, 0,
		[WeakThis](const FTrainingOption&, AActor* SpawnedActor, const int32)
		{
			if (UVehicleStarterTowComponent* StarterTow = WeakThis.Get())
			{
				StarterTow->OnSquadSpawned(SpawnedActor);
			}
		},
		FRotator(0.f, Vehicle.GetActorRotation().Yaw, 0.f), OwningPlayer);
	if (not bIsQueued)
	{
		// The spawner has already said why.
		Stop();
	}
}

void UVehicleStarterTowComponent::OnSquadSpawned(AActor* SpawnedActor)
{
	M_Squad = Cast<ASquadController>(SpawnedActor);
	if (M_Squad.IsValid())
	{
		return;
	}
	RTSFunctionLibrary::ReportError(TEXT("Starter tow: the squad did not spawn for ") + GetNameSafe(GetOwner()));
	Stop();
}

void UVehicleStarterTowComponent::TryHookGun(ATankMaster& Vehicle)
{
	// Still loading is not an error; a squad that is gone was killed before it could be hooked.
	if (not M_Squad.IsValid())
	{
		if (M_Squad.IsStale())
		{
			Stop();
		}
		return;
	}
	ATeamWeaponController* TeamWeaponController = Cast<ATeamWeaponController>(M_Squad.Get());
	if (IsValid(TeamWeaponController) && TeamWeaponController->GetIsSquadFullyLoaded()
		&& Vehicle.TryTowTeamWeaponAtOnce(*TeamWeaponController))
	{
		bM_HasHookedGun = true;
		Stop();
		return;
	}
	if (++M_HookAttempts < StarterTowConstants::MaxHookAttempts)
	{
		return;
	}
	RTSFunctionLibrary::ReportError(TEXT("Starter tow: could not hook the gun onto ") + Vehicle.GetName() +
		TEXT(". Does it have a CargoComponent with enough seats and a tow mesh?"));
	Stop();
}

void UVehicleStarterTowComponent::Stop()
{
	if (const UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_StepTimer);
	}
}
