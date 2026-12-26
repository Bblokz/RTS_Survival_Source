// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WarsawVaultTypes.h"

#include "NavAreas/NavArea_Null.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Kismet/GameplayStatics.h"
#include "RTS_Survival/Utils/CollisionSetup/FRTS_CollisionSetup.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundConcurrency.h"

void FWarsawVaultProps::CreateNavBoxes(AActor& Owner, USceneComponent* Root, TArray<TObjectPtr<UBoxComponent>>& OutBoxes)
{
	for (int32 Index = 0; Index < MaxNavBlocks; ++Index)
	{
		UBoxComponent* const Box = Owner.CreateDefaultSubobject<UBoxComponent>(*FString::Printf(TEXT("NavBlock%d"), Index));
		Box->SetupAttachment(Root);
		Box->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Box->SetGenerateOverlapEvents(false);
		Box->SetCanEverAffectNavigation(false);
		Box->bDynamicObstacle = true;
		Box->SetAreaClassOverride(UNavArea_Null::StaticClass());
		Box->SetVisibility(false);
		Box->SetHiddenInGame(true);
		OutBoxes.Add(Box);
	}
}

void FWarsawVaultProps::ApplyNavBlocks(const TArray<FWarsawNavBlock>& Blocks, const TArray<TObjectPtr<UBoxComponent>>& Boxes)
{
	for (int32 Index = 0; Index < Boxes.Num(); ++Index)
	{
		UBoxComponent* const Box = Boxes[Index];
		if (not IsValid(Box))
		{
			continue;
		}
		const bool bIsUsed = Blocks.IsValidIndex(Index) && not Blocks[Index].HalfSize.IsNearlyZero();
		if (bIsUsed)
		{
			Box->SetRelativeLocationAndRotation(Blocks[Index].Center, FRotator(0.f, Blocks[Index].Yaw, 0.f));
			Box->SetBoxExtent(Blocks[Index].HalfSize, false);
		}
		Box->SetCanEverAffectNavigation(bIsUsed);
	}
}

UStaticMeshComponent* FWarsawVaultProps::CreateMesh(AActor& Owner, USceneComponent* Root, const FName& Name)
{
	UStaticMeshComponent* const Mesh = Owner.CreateDefaultSubobject<UStaticMeshComponent>(Name);
	Mesh->SetupAttachment(Root);
	Mesh->SetCanEverAffectNavigation(false);
	Mesh->SetReceivesDecals(false);
	return Mesh;
}

void FWarsawVaultProps::SetupBlockerCollision(UStaticMeshComponent* Mesh)
{
	constexpr bool bBlockWeapons = true;
	FRTS_CollisionSetup::SetupObstacleCollision(Mesh, bBlockWeapons);
}

UNiagaraComponent* FWarsawVaultProps::StartLoop(const FWarsawPropEffect& Effect, USceneComponent* Parent)
{
	if (not IsValid(Effect.System) || not IsValid(Parent))
	{
		return nullptr;
	}
	constexpr bool bAutoDestroy = false;
	UNiagaraComponent* const Loop = UNiagaraFunctionLibrary::SpawnSystemAttached(
		Effect.System, Parent, NAME_None, Effect.Offset, FRotator::ZeroRotator, EAttachLocation::KeepRelativeOffset, bAutoDestroy);
	if (IsValid(Loop))
	{
		Loop->SetRelativeScale3D(FVector(Effect.Scale));
	}
	return Loop;
}

void FWarsawVaultProps::StopLoops(TArray<TObjectPtr<UNiagaraComponent>>& Loops)
{
	for (UNiagaraComponent* const Loop : Loops)
	{
		if (not IsValid(Loop))
		{
			continue;
		}
		Loop->SetAutoDestroy(true);
		Loop->Deactivate();
	}
	Loops.Reset();
}

void FWarsawVaultProps::PlayOnce(const AActor& Owner, const FWarsawPropEffect& Effect, USoundAttenuation* Attenuation,
                                 USoundConcurrency* Concurrency)
{
	const FVector Location = Owner.GetActorTransform().TransformPosition(Effect.Offset);
	if (IsValid(Effect.System))
	{
		UNiagaraFunctionLibrary::SpawnSystemAtLocation(&Owner, Effect.System, Location, Owner.GetActorRotation(), FVector(Effect.Scale));
	}
	if (IsValid(Effect.Sound))
	{
		constexpr float Volume = 1.f;
		constexpr float Pitch = 1.f;
		constexpr float StartTime = 0.f;
		UGameplayStatics::PlaySoundAtLocation(&Owner, Effect.Sound, Location, FRotator::ZeroRotator, Volume, Pitch, StartTime,
		                                      Attenuation, Concurrency);
	}
}
