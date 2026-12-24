// Copyright (C) Bas Blokzijl - All rights reserved.


#include "FieldConstruction.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/RTSComponents/CargoMechanic/Cargo/Cargo.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Utils/CollisionSetup/FRTS_CollisionSetup.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "TimerManager.h"

const int32 AFieldConstruction::DamagePercentage = 50;

// Sets default values
AFieldConstruction::AFieldConstruction(const FObjectInitializer& ObjectInitializer)
	: ADestructableEnvActor(ObjectInitializer)
{
	PrimaryActorTick.bCanEverTick = false;
	PrimaryActorTick.bStartWithTickEnabled = false;
}

void AFieldConstruction::BeginPlay()
{
	Super::BeginPlay();
	BeginPlay_BindToOwningPlayerChanges();
}

void AFieldConstruction::BeginPlay_BindToOwningPlayerChanges()
{
	URTSComponent* OwnRTSComponent = FindComponentByClass<URTSComponent>();
	if (not IsValid(OwnRTSComponent))
	{
		return;
	}
	OwnRTSComponent->OnOwningPlayerChanged.AddUObject(this, &AFieldConstruction::OnOwningPlayerChanged);
}

void AFieldConstruction::OnOwningPlayerChanged(const uint8 /*OldOwningPlayer*/, const uint8 /*NewOwningPlayer*/)
{
	ApplyCollisionRequest();
}

void AFieldConstruction::PostInitializeComponents()
{
	Super::PostInitializeComponents();

	FieldConstructionMesh = FindComponentByClass<UStaticMeshComponent>();
	M_CargoComponent = FindComponentByClass<UCargo>();
}

void AFieldConstruction::OnUnitDies(const ERTSDeathType DeathType)
{
	if (not IsUnitAlive())
	{
		return;
	}

	OnUnitDies_HandleGarrisonState();
	Super::OnUnitDies(DeathType);
}

bool AFieldConstruction::GetIsValidFieldConstructionMesh()
{
	if (IsValid(FieldConstructionMesh))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(
		this,
		"FieldConstructionMesh",
		"AFieldConstruction::GetIsValidFieldConstructionMesh",
		this);
	return false;
}

bool AFieldConstruction::EnsureCargoComponentIsValid() const
{
	if (not IsValid(M_CargoComponent))
	{
		return false;
	}

	return true;
}

void AFieldConstruction::OnUnitDies_HandleGarrisonState()
{
	if (not EnsureCargoComponentIsValid())
	{
		return;
	}

	M_CargoComponent->ApplyDamageToGarrisonedSquads(DamagePercentage);
}

void AFieldConstruction::SetupCollision(const int32 OwningPlayer, const bool bBlockPlayerProjectiles, const bool bOverlapTanks)
{
	M_CollisionRequest.bIsSet = true;
	M_CollisionRequest.OwningPlayerFromBlueprint = OwningPlayer;
	M_CollisionRequest.bBlockPlayerProjectiles = bBlockPlayerProjectiles;
	M_CollisionRequest.bOverlapTanks = bOverlapTanks;
	ApplyCollisionRequest();
}

void AFieldConstruction::TakeSideOf(const int32 OwningPlayer)
{
	M_CollisionRequest.OwningPlayerFromBlueprint = OwningPlayer;
	ApplyCollisionRequest();
}

void AFieldConstruction::ApplyCollisionRequest()
{
	if (not M_CollisionRequest.bIsSet)
	{
		return;
	}
	// The Blueprints pass a literal side by faction. The owner on the construction's own RTS component is the
	// player it was built for and wins whenever it is a player.
	const int32 OwnOwningPlayer = FRTSPlayers::GetOwningPlayerOfActor(this);
	const int32 CollisionOwningPlayer = FRTSPlayers::IsValidPlayer(OwnOwningPlayer)
		                                    ? OwnOwningPlayer
		                                    : M_CollisionRequest.OwningPlayerFromBlueprint;
	TArray<UMeshComponent*> MeshComponents;
	GetComponents<UMeshComponent>(MeshComponents);
	for (UMeshComponent* MeshComp : MeshComponents)
	{
		if (not IsValid(MeshComp))
		{
			continue;
		}
		FRTS_CollisionSetup::SetupFieldConstructionMeshCollision(MeshComp, CollisionOwningPlayer,
		                                                         M_CollisionRequest.bBlockPlayerProjectiles,
		                                                         M_CollisionRequest.bOverlapTanks);
	}
}

void AFieldConstruction::InitialiseFromPreview(UStaticMeshComponent* PreviewMeshComponent, float ConstructionDuration)
{
	if (not GetIsValidFieldConstructionMesh())
	{
		return;
	}

	if (not IsValid(PreviewMeshComponent))
	{
		// AI field construction orders have no player preview to fade from: the construction shows its own materials
		// at once (the build timer runs in the ability component either way).
		return;
	}

	M_ConstructionTime = FMath::Max(ConstructionDuration, 0.f);
	M_PreviewMaterial = PreviewMeshComponent->GetMaterial(0);

	M_OriginalMaterials.Reset();
	const int32 NumMaterials = FieldConstructionMesh->GetNumMaterials();
	for (int32 MaterialIndex = 0; MaterialIndex < NumMaterials; ++MaterialIndex)
	{
		M_OriginalMaterials.Add(FieldConstructionMesh->GetMaterial(MaterialIndex));
	}

	ApplyPreviewMaterial();

	if (M_ConstructionTime <= 0.f)
	{
		RestoreOriginalMaterialSlots(1.f);
		return;
	}

	if (UWorld* World = GetWorld())
	{
		constexpr float MaterialUpdateFrequencySeconds = 0.1f;
		World->GetTimerManager().SetTimer(
			M_ConstructionMaterialTimer,
			this,
			&AFieldConstruction::RestoreMaterialsOverTime,
			MaterialUpdateFrequencySeconds,
			true);
	}
}

void AFieldConstruction::StopConstructionMaterialTimer()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_ConstructionMaterialTimer);
	}
}

void AFieldConstruction::ApplyPreviewMaterial()
{
	if (not GetIsValidFieldConstructionMesh())
	{
		return;
	}

	if (not IsValid(M_PreviewMaterial))
	{
		RTSFunctionLibrary::ReportError("Preview material invalid in AFieldConstruction::ApplyPreviewMaterial");
		return;
	}

	const int32 NumMaterials = FieldConstructionMesh->GetNumMaterials();
	for (int32 MaterialIndex = 0; MaterialIndex < NumMaterials; ++MaterialIndex)
	{
		FieldConstructionMesh->SetMaterial(MaterialIndex, M_PreviewMaterial);
	}
}

void AFieldConstruction::RestoreMaterialsOverTime()
{
	if (not GetIsValidFieldConstructionMesh())
	{
		StopConstructionMaterialTimer();
		return;
	}

	if (M_ConstructionTime <= 0.f)
	{
		StopConstructionMaterialTimer();
		return;
	}

	UWorld* World = GetWorld();
	if (not World)
	{
		RTSFunctionLibrary::ReportError("World invalid while restoring construction materials.");
		StopConstructionMaterialTimer();
		return;
	}

	M_ConstructionElapsed += World->GetDeltaSeconds();
	const float BuildProgress = FMath::Clamp(M_ConstructionElapsed / M_ConstructionTime, 0.f, 1.f);
	RestoreOriginalMaterialSlots(BuildProgress);

	if (BuildProgress >= 1.f)
	{
		StopConstructionMaterialTimer();
	}
}

void AFieldConstruction::RestoreOriginalMaterialSlots(const float BuildProgress)
{
	if (not GetIsValidFieldConstructionMesh())
	{
		return;
	}

	if (M_OriginalMaterials.Num() <= 0)
	{
		return;
	}

	const int32 TotalSlots = FieldConstructionMesh->GetNumMaterials();
	const int32 SlotsToRestore = FMath::Clamp(
		FMath::CeilToInt(static_cast<float>(TotalSlots) * BuildProgress),
		0,
		TotalSlots);

	for (int32 MaterialIndex = 0; MaterialIndex < SlotsToRestore; ++MaterialIndex)
	{
		if (M_OriginalMaterials.IsValidIndex(MaterialIndex))
		{
			FieldConstructionMesh->SetMaterial(MaterialIndex, M_OriginalMaterials[MaterialIndex]);
		}
	}
}
