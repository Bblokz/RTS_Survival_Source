// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RuinSectionSet.h"

#include "Engine/StaticMesh.h"
#include "GameFramework/Actor.h"
#include "PhysicsEngine/BodySetup.h"

const FRuinFallSounds* URuinFallSettings::FindSounds(const float WallArea) const
{
	const FRuinFallSounds* Best = nullptr;
	for (const FRuinFallSounds& Set : Sounds)
	{
		if (WallArea >= Set.FromWallArea && (Best == nullptr || Set.FromWallArea >= Best->FromWallArea))
		{
			Best = &Set;
		}
	}
	return Best;
}

double FRuinSectionRow::GetSquaredWallDistance(const FVector& LocalPoint) const
{
	double Nearest = TNumericLimits<double>::Max();
	for (const FIntVector& Point : WallPoints)
	{
		Nearest = FMath::Min(Nearest, FVector::DistSquared(FVector(Point), LocalPoint));
	}
	return Nearest;
}

double URuinSectionSet::GetWallDistance(const FVector& LocalPoint) const
{
	double Nearest = TNumericLimits<double>::Max();
	for (const FRuinSectionRow& Section : Sections)
	{
		Nearest = FMath::Min(Nearest, Section.GetSquaredWallDistance(LocalPoint));
	}
	return FMath::Sqrt(Nearest);
}

int32 URuinSectionSet::FindHolder(const FVector& LocalPoint, const TFunctionRef<bool(int32)> GetMayHold) const
{
	double Nearest = TNumericLimits<double>::Max();
	int32 Holder = INDEX_NONE;
	for (int32 Section = 0; Section < Sections.Num(); ++Section)
	{
		const double Distance = GetMayHold(Section) ? Sections[Section].GetSquaredWallDistance(LocalPoint) : Nearest;
		if (Distance < Nearest)
		{
			Nearest = Distance;
			Holder = Section;
		}
	}
	return Holder != INDEX_NONE ? Holder : FindHolderByHulls(LocalPoint, GetMayHold);
}

int32 URuinSectionSet::FindHolderByHulls(const FVector& LocalPoint, const TFunctionRef<bool(int32)> GetMayHold) const
{
	constexpr double MiddleWeight = 0.01;
	// A thing further from every wall than this hangs on the section whose box is nearest.
	float WallDistance = 150.f;
	double BoxDistance = TNumericLimits<double>::Max();
	int32 ByWall = INDEX_NONE;
	int32 ByBox = INDEX_NONE;
	for (int32 Section = 0; Section < Sections.Num(); ++Section)
	{
		if (not GetMayHold(Section))
		{
			continue;
		}
		const FBox Bounds = Sections[Section].GetBounds();
		const double ToBox = Bounds.ComputeSquaredDistanceToPoint(LocalPoint) + MiddleWeight * FVector::DistSquared(Bounds.GetCenter(), LocalPoint);
		if (ToBox < BoxDistance)
		{
			BoxDistance = ToBox;
			ByBox = Section;
		}
		const UStaticMesh* const Mesh = Sections[Section].Mesh;
		const UBodySetup* const Body = IsValid(Mesh) ? Mesh->GetBodySetup() : nullptr;
		if (Body == nullptr || Body->AggGeom.GetElementCount() == 0)
		{
			continue;
		}
		FVector UnusedPoint;
		FVector UnusedNormal;
		constexpr bool bWithConvexShapes = true;
		const float ToWall = Body->GetClosestPointAndNormal(LocalPoint, FTransform::Identity, UnusedPoint, UnusedNormal, bWithConvexShapes);
		if (ToWall < WallDistance)
		{
			WallDistance = ToWall;
			ByWall = Section;
		}
	}
	return ByWall != INDEX_NONE ? ByWall : ByBox;
}

URuinSectionSet* URuinFallCatalog::FindSet(const AActor& Actor) const
{
	FString Name = Actor.GetClass()->GetName();
	Name.RemoveFromEnd(TEXT("_C"));
	const FRuinPatterns* const Patterns = Pieces.Find(FName(*Name));
	if (Patterns == nullptr || Patterns->Sets.IsEmpty())
	{
		return nullptr;
	}
	// Whole metres: the place of a map actor is the same on host and guest.
	constexpr double CmPerStep = 100.;
	const FVector Place = Actor.GetActorLocation() / CmPerStep;
	const uint32 Hash = HashCombineFast(GetTypeHash(FMath::RoundToInt32(Place.X)), GetTypeHash(FMath::RoundToInt32(Place.Y)));
	return Patterns->Sets[MurmurFinalize32(Hash) % uint32(Patterns->Sets.Num())];
}

TArray<UStaticMesh*> URuinFallSettings::GetAllRubble() const
{
	TArray<UStaticMesh*> Meshes;
	for (const TArray<TObjectPtr<UStaticMesh>>* const Kind : {&RubbleMeshes, &BlockMeshes, &HeapMeshes})
	{
		for (UStaticMesh* const Mesh : *Kind)
		{
			Meshes.Add(Mesh);
		}
	}
	Meshes.Add(RailMesh);
	return Meshes;
}
