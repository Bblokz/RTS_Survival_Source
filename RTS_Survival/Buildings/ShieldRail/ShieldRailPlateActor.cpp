// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailPlateActor.h"

#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "ShieldRailNetwork.h"
#include "ShieldRailPieceSet.h"

AShieldRailPlateActor::AShieldRailPlateActor()
{
	PrimaryActorTick.bCanEverTick = false;
	SetCanBeDamaged(false);
	M_Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(M_Root);
}

void AShieldRailPlateActor::SetPieceSet(UShieldRailPieceSet* PieceSet)
{
	M_PieceSet = PieceSet;
}

void AShieldRailPlateActor::ShowPlates(
	const TArray<FShieldRailRegion>& Regions, const FShieldRailNetwork& Network, const FShieldRailTerrain& Terrain)
{
	if (not IsValid(M_PieceSet))
	{
		RTSFunctionLibrary::ReportError(TEXT("ShieldRailPlateActor: no piece set, the platforms have no materials."));
	}
	RemoveOldPlates(Regions);
	for (const FShieldRailRegion& Region : Regions)
	{
		FShieldRailPlateView& View = M_Views.FindOrAdd(Region.Id);
		const bool bIsNew = not IsValid(View.Mesh);
		if (bIsNew)
		{
			AddMeshComponent(View);
		}
		View.Mesh->SetWorldTransform(FTransform(
			FRotator(0.0, Region.YawDegrees, 0.0), FVector(Region.Centre, Terrain.GetGroundHeight(Region.Centre))));
		FShieldRailPlateShape Shape = ShieldRailPlateMesh::MakeShape(Region, Regions, Network);
		if (not bIsNew && View.HalfExtent == Region.HalfExtent && View.Shape == Shape)
		{
			continue;
		}
		View.HalfExtent = Region.HalfExtent;
		View.Shape = MoveTemp(Shape);
		FillMesh(Region, View);
	}
}

void AShieldRailPlateActor::RemoveOldPlates(const TArray<FShieldRailRegion>& Regions)
{
	for (auto It = M_Views.CreateIterator(); It; ++It)
	{
		const int32 RegionId = It.Key();
		if (Regions.ContainsByPredicate([RegionId](const FShieldRailRegion& Region) { return Region.Id == RegionId; }))
		{
			continue;
		}
		if (IsValid(It.Value().Mesh))
		{
			It.Value().Mesh->DestroyComponent();
		}
		It.RemoveCurrent();
	}
}

void AShieldRailPlateActor::AddMeshComponent(FShieldRailPlateView& View)
{
	View.Mesh = NewObject<UProceduralMeshComponent>(this);
	View.Mesh->SetupAttachment(M_Root);
	View.Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	View.Mesh->SetCanEverAffectNavigation(false);
	// Maps paint roads and floors with decals; those would show on top.
	View.Mesh->SetReceivesDecals(false);
	View.Mesh->RegisterComponent();
	AddInstanceComponent(View.Mesh);
}

void AShieldRailPlateActor::FillMesh(const FShieldRailRegion& Region, const FShieldRailPlateView& View) const
{
	const auto Sections = ShieldRailPlateMesh::MakeMesh(Region, View.Shape);
	for (int32 SectionIndex = 0; SectionIndex < Sections.Num(); ++SectionIndex)
	{
		const FShieldRailPlateSection& Section = Sections[SectionIndex];
		TArray<FProcMeshTangent> Tangents;
		Tangents.Reserve(Section.Tangents.Num());
		for (const FVector& Tangent : Section.Tangents)
		{
			Tangents.Emplace(Tangent, false);
		}
		View.Mesh->CreateMeshSection_LinearColor(
			SectionIndex, Section.Vertices, Section.Triangles, Section.Normals, Section.UVs, TArray<FLinearColor>(), Tangents,
			false);
		if (IsValid(M_PieceSet))
		{
			View.Mesh->SetMaterial(
				SectionIndex, M_PieceSet->GetPlateMaterial(static_cast<EShieldRailPlateSurface>(SectionIndex)));
		}
	}
}
