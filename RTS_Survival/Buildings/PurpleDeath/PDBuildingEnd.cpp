// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDBuildingEnd.h"

#include "GameFramework/Actor.h"
#include "Kismet/GameplayStatics.h"
#include "RTS_Survival/Collapse/CollapseFXParameters.h"
#include "RTS_Survival/Collapse/DestroySpawnActorsParameters.h"
#include "RTS_Survival/Collapse/FRTS_Collapse/FRTS_Collapse.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundConcurrency.h"

void PDBuilding::HideHealthBar(const AActor& Building)
{
	const UHealthComponent* const Health = Building.FindComponentByClass<UHealthComponent>();
	if (IsValid(Health))
	{
		Health->MakeHealthBarInvisible();
	}
}

void PDBuilding::LeaveHusk(AActor& Building, const TSoftClassPtr<AActor>& HuskClass, TFunction<void(AActor*)> OnHuskSpawned)
{
	FDestroySpawnActorsParameters Remains;
	Remains.DelayTillDestroyActor = 0.f;
	if (not HuskClass.IsNull())
	{
		// The place of the building is added to this, its rotation is not.
		FDestroySpawnActor Husk;
		Husk.ActorToSpawn = HuskClass;
		Husk.SpawnTransform.SetRotation(Building.GetActorQuat());
		Remains.ActorsToSpawn.Add(Husk);
	}
	FRTS_Collapse::OnDestroySpawnActors(&Building, Remains, FCollapseFX(), MoveTemp(OnHuskSpawned));
}

void PDBuilding::PlaySound(const AActor& Building, USoundBase* const Sound, const FVector& LocalPlace, const FSoundSettings& Settings)
{
	if (not IsValid(Sound) || Building.IsHidden())
	{
		return;
	}
	UGameplayStatics::PlaySoundAtLocation(&Building, Sound, Building.GetActorTransform().TransformPosition(LocalPlace),
	                                      FRotator::ZeroRotator, Settings.Volume, 1.f, 0.f, Settings.Attenuation, Settings.Concurrency);
}
