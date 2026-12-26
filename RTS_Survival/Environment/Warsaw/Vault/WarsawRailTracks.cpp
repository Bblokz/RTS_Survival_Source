// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WarsawRailTracks.h"

#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"

AWarsawRailTracks::AWarsawRailTracks()
{
	PrimaryActorTick.bCanEverTick = false;
	Pieces = CreateDefaultSubobject<UHierarchicalInstancedStaticMeshComponent>(TEXT("Pieces"));
	SetRootComponent(Pieces);
	Pieces->SetMobility(EComponentMobility::Static);
	Pieces->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Pieces->SetCanEverAffectNavigation(false);
}

int32 AWarsawRailTracks::GetNumPieces() const
{
	return Pieces->GetInstanceCount();
}

void AWarsawRailTracks::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	Pieces->SetStaticMesh(PieceAsset);
	Pieces->ClearInstances();
	for (const FWarsawRailLine& Line : Lines)
	{
		LayLine(Line);
	}
}

void AWarsawRailTracks::LayLine(const FWarsawRailLine& Line)
{
	for (int32 PointIndex = 1; PointIndex < Line.Points.Num(); ++PointIndex)
	{
		const FVector Start = Line.Points[PointIndex - 1];
		const FVector Step = Line.Points[PointIndex] - Start;
		const float Length = Step.Size();
		const int32 NumPieces = FMath::Max(FMath::RoundToInt(Length / PieceLength), 1);
		// Whole pieces only: each is stretched a little, so the rails meet at the corners.
		const FVector Scale(Length / (NumPieces * PieceLength), 1.f, 1.f);
		for (int32 PieceIndex = 0; PieceIndex < NumPieces; ++PieceIndex)
		{
			const FVector Middle = Start + Step * ((PieceIndex + 0.5f) / NumPieces);
			Pieces->AddInstance(FTransform(Step.Rotation(), Middle, Scale));
		}
	}
}
