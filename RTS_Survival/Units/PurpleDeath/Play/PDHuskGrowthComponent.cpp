// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDHuskGrowthComponent.h"

#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Materials/MaterialInterface.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace PDHuskGrowthStatics
{
	// Names in the Blueprints of the T-34/85 and its turret.
	const FName Hull(TEXT("Hull"));
	const FName Turret(TEXT("MainTurretMesh"));
	const FName PaintedParts[] = {Hull, TEXT("HullMg"), TEXT("Turret"), Turret};

	UMeshComponent* FindMesh(const TArray<UMeshComponent*>& Meshes, const FName Name)
	{
		UMeshComponent* const* const Found = Meshes.FindByPredicate([Name](const UMeshComponent* const Mesh)
		{
			return Mesh->GetFName() == Name;
		});
		return Found != nullptr ? *Found : nullptr;
	}
}

void UPDHuskGrowthComponent::BeginPlay()
{
	Super::BeginPlay();
	ATankMaster* const Tank = Cast<ATankMaster>(GetOwner());
	if (not IsValid(Tank))
	{
		RTSFunctionLibrary::ReportError("Husk growth is only for tanks: " + GetNameSafe(GetOwner()));
		return;
	}
	// The turret is an actor of its own in one of the tank's slots.
	TArray<UMeshComponent*> Meshes;
	constexpr bool bWithTurrets = true;
	Tank->GetComponents(Meshes, bWithTurrets);
	PaintArmor(Meshes);
	Grow(HullGrowth, PDHuskGrowthStatics::FindMesh(Meshes, PDHuskGrowthStatics::Hull), TEXT("HuskHullGrowth"));
	Grow(TurretGrowth, PDHuskGrowthStatics::FindMesh(Meshes, PDHuskGrowthStatics::Turret), TEXT("HuskTurretGrowth"));
	Tank->AddWreckSpawnedHook([WeakThis = TWeakObjectPtr<UPDHuskGrowthComponent>(this)](AActor* /*Wreck*/)
	{
		if (WeakThis.IsValid())
		{
			WeakThis->RemoveGrowth();
		}
	});
}

void UPDHuskGrowthComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	RemoveGrowth();
	Super::EndPlay(EndPlayReason);
}

int32 UPDHuskGrowthComponent::GetNumPieces() const
{
	int32 NumPieces = 0;
	for (const USkeletalMeshComponent* const Piece : M_Pieces)
	{
		NumPieces += IsValid(Piece) ? 1 : 0;
	}
	return NumPieces;
}

void UPDHuskGrowthComponent::PaintArmor(const TArray<UMeshComponent*>& Meshes) const
{
	if (not IsValid(HuskArmor))
	{
		return;
	}
	for (const FName Name : PDHuskGrowthStatics::PaintedParts)
	{
		UMeshComponent* const Mesh = PDHuskGrowthStatics::FindMesh(Meshes, Name);
		const int32 NumSlots = IsValid(Mesh) ? Mesh->GetNumMaterials() : 0;
		for (int32 Slot = 0; Slot < NumSlots; ++Slot)
		{
			Mesh->SetMaterial(Slot, HuskArmor);
		}
	}
}

void UPDHuskGrowthComponent::Grow(USkeletalMesh* const Growth, UMeshComponent* const Host, const FName PieceName)
{
	if (not IsValid(Growth) || not IsValid(Host))
	{
		RTSFunctionLibrary::ReportError("The Husk Tank misses a growth mesh or the part it sits on: " + PieceName.ToString()
			+ " on " + GetNameSafe(GetOwner()));
		return;
	}
	USkeletalMeshComponent* const Piece = NewObject<USkeletalMeshComponent>(GetOwner(), PieceName);
	Piece->SetupAttachment(Host);
	Piece->SetSkeletalMeshAsset(Growth);
	// Hits stay with the tank.
	Piece->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Piece->SetGenerateOverlapEvents(false);
	Piece->SetCanEverAffectNavigation(false);
	Piece->RegisterComponent();
	M_Pieces.Add(Piece);
}

void UPDHuskGrowthComponent::RemoveGrowth()
{
	for (USkeletalMeshComponent* const Piece : M_Pieces)
	{
		if (IsValid(Piece))
		{
			Piece->DestroyComponent();
		}
	}
	M_Pieces.Reset();
}
