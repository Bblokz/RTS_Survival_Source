// Copyright (C) Bas Blokzijl - All rights reserved.

#include "SquadStrandTestHelpers.h"

#if RTS_WITH_MAP_TESTS

#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

AActor* SquadStrandTestHelpers::StrandOnBlock(UWorld& World, const TArray<ASquadUnit*>& Soldiers, const FVector& Ground,
                                              const double HeightCm)
{
	constexpr double CubeCm = 100.0;
	constexpr double WidthCm = 600.0;
	constexpr double ApartCm = 90.0;
	constexpr double LiftCm = 5.0;
	UStaticMesh* const Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	AStaticMeshActor* const Block = World.SpawnActor<AStaticMeshActor>(Ground + FVector::UpVector * HeightCm * 0.5, FRotator::ZeroRotator);
	if (not IsValid(Block) || not IsValid(Cube))
	{
		return nullptr;
	}
	UStaticMeshComponent* const Mesh = Block->GetStaticMeshComponent();
	Mesh->SetMobility(EComponentMobility::Movable);
	Mesh->SetCanEverAffectNavigation(false);
	Mesh->SetStaticMesh(Cube);
	Mesh->SetWorldScale3D(FVector(WidthCm, WidthCm, HeightCm) / CubeCm);
	Mesh->SetCollisionProfileName(TEXT("BlockAll"));
	for (int32 Index = 0; Index < Soldiers.Num(); ++Index)
	{
		const double HalfHeight = Soldiers[Index]->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
		const double Side = (Index - (Soldiers.Num() - 1) * 0.5) * ApartCm;
		Soldiers[Index]->SetActorLocation(Ground + FVector(0.0, Side, HeightCm + HalfHeight + LiftCm), false, nullptr,
		                                  ETeleportType::TeleportPhysics);
	}
	return Block;
}

void SquadStrandTestHelpers::WallIn(AActor& Block)
{
	constexpr double CubeCm = 100.0;
	constexpr double WallCm = 400.0;
	constexpr double ThickCm = 40.0;
	const FBox Bounds = Block.GetComponentsBoundingBox();
	const FVector Size = Bounds.GetSize();
	for (const FVector& Side : {FVector::ForwardVector, FVector::BackwardVector, FVector::RightVector, FVector::LeftVector})
	{
		UStaticMeshComponent* const Wall = NewObject<UStaticMeshComponent>(&Block);
		Wall->SetMobility(EComponentMobility::Movable);
		Wall->SetCanEverAffectNavigation(false);
		Wall->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
		Wall->SetCollisionProfileName(TEXT("BlockAll"));
		Wall->RegisterComponent();
		const FVector Along(FMath::Abs(Side.X) > 0.5 ? ThickCm : Size.X, FMath::Abs(Side.X) > 0.5 ? Size.Y : ThickCm, WallCm);
		Wall->SetWorldTransform(FTransform(FRotator::ZeroRotator,
		                                   Bounds.GetCenter() + Side * Size * 0.5 + FVector::UpVector * (Size.Z + WallCm) * 0.5,
		                                   Along / CubeCm));
	}
}

TArray<ASquadUnit*> SquadStrandTestHelpers::GetLivingSoldiers(const ASquadController& Squad)
{
	return Squad.GetSquadUnitsForNetRoster().FilterByPredicate(
		[](ASquadUnit* const Soldier) { return RTSFunctionLibrary::RTSIsValid(Soldier); });
}

#endif
