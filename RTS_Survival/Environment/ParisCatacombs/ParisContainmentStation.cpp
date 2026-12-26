// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ParisContainmentStation.h"

#include "NiagaraComponent.h"
#include "Components/AudioComponent.h"
#include "Components/LightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "RTS_Survival/Utils/CollisionSetup/FRTS_CollisionSetup.h"

namespace ParisContainmentStationConstants
{
	// "Running" in M_ParisCatacombs reads this custom primitive data slot.
	constexpr int32 RunningDataIndex = 0;
	constexpr float SoundFadeSeconds = 1.2f;
	constexpr float SoundVolume = 1.f;
	constexpr float SilentVolume = 0.f;
}

AParisContainmentStation::AParisContainmentStation(const FObjectInitializer& ObjectInitializer)
	: AEnvironmentActor(ObjectInitializer)
{
	PrimaryActorTick.bCanEverTick = false;
	StationRoot = CreateDefaultSubobject<USceneComponent>(TEXT("StationRoot"));
	SetRootComponent(StationRoot);
}

void AParisContainmentStation::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	if (not bM_IsStateRequested)
	{
		bM_IsRunning = bStartsRunning;
	}
	ApplyMeshLook();
	ApplyLights();
}

void AParisContainmentStation::BeginPlay()
{
	Super::BeginPlay();
	if (not bM_IsStateRequested)
	{
		bM_IsRunning = bStartsRunning;
	}
	BeginPlay_SetupCollision();
	ApplyMeshLook();
	ApplyLights();
	ApplyEffects();
	ApplySounds();
}

void AParisContainmentStation::SetRunning(const bool bRunning)
{
	bM_IsStateRequested = true;
	if (bM_IsRunning == bRunning)
	{
		return;
	}
	bM_IsRunning = bRunning;
	ApplyMeshLook();
	ApplyLights();
	// Before BeginPlay the effects and sounds wait for it.
	if (not HasActorBegunPlay())
	{
		return;
	}
	ApplyEffects();
	ApplySounds();
}

void AParisContainmentStation::BeginPlay_SetupCollision() const
{
	const TInlineComponentArray<UStaticMeshComponent*> Meshes(this);
	for (UStaticMeshComponent* const Mesh : Meshes)
	{
		constexpr bool bOverlapTanks = false;
		FRTS_CollisionSetup::SetupDestructibleEnvActorMeshCollision(Mesh, bOverlapTanks);
		// The plant is no target: clicks must reach the ground between its parts.
		Mesh->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);
	}
}

void AParisContainmentStation::ApplyMeshLook() const
{
	const TInlineComponentArray<UStaticMeshComponent*> Meshes(this);
	for (UStaticMeshComponent* const Mesh : Meshes)
	{
		Mesh->SetCustomPrimitiveDataFloat(ParisContainmentStationConstants::RunningDataIndex, bM_IsRunning ? 1.f : 0.f);
	}
}

void AParisContainmentStation::ApplyLights() const
{
	const TInlineComponentArray<ULightComponent*> Lights(this);
	for (ULightComponent* const Light : Lights)
	{
		Light->SetVisibility(bM_IsRunning);
	}
}

void AParisContainmentStation::ApplyEffects() const
{
	const TInlineComponentArray<UNiagaraComponent*> Effects(this);
	for (UNiagaraComponent* const Effect : Effects)
	{
		Effect->SetActive(bM_IsRunning);
	}
}

void AParisContainmentStation::ApplySounds() const
{
	const TInlineComponentArray<UAudioComponent*> Sounds(this);
	for (UAudioComponent* const Sound : Sounds)
	{
		if (bM_IsRunning)
		{
			Sound->FadeIn(ParisContainmentStationConstants::SoundFadeSeconds, ParisContainmentStationConstants::SoundVolume);
			continue;
		}
		Sound->FadeOut(ParisContainmentStationConstants::SoundFadeSeconds, ParisContainmentStationConstants::SilentVolume);
	}
}
