// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PurpleDeathTerrainProbe.h"

#include "Engine/World.h"

namespace PurpleDeathTerrainProbe
{
	// Everything up to this height above the ground it comes from is climbed; higher is a wall.
	constexpr float ClimbCm = 170.f;
	constexpr float DropCm = 260.f;
	constexpr float HeadroomCm = 30.f;
	constexpr float RingRadiusCm = 900.f;
	constexpr int32 RingPoints = 12;
	constexpr float RingUpCm = 1200.f;
	constexpr float RingDownCm = 3000.f;
}

FPurpleDeathTerrainSample FPurpleDeathTerrainProbe::Sample(const FVector& From, const FVector2D& Location)
{
	using namespace PurpleDeathTerrainProbe;
	FPurpleDeathTerrainSample Ground;
	Ground.Height = From.Z;
	const UWorld* const World = M_World.Get();
	if (World == nullptr)
	{
		return Ground;
	}
	const FCollisionObjectQueryParams StaticOnly(ECC_WorldStatic);
	const FVector Above(Location, From.Z + ClimbCm + HeadroomCm);
	FHitResult Hit;
	// Across first, at climbing height: a thin wall between the two cells stops the growth too.
	if (World->LineTraceSingleByObjectType(Hit, FVector(From.X, From.Y, Above.Z), Above, StaticOnly, M_QueryParams))
	{
		Ground.bIsOpen = false;
		return Ground;
	}
	const FVector Below(Location, From.Z - DropCm);
	if (not World->LineTraceSingleByObjectType(Hit, Above, Below, StaticOnly, M_QueryParams) || Hit.bStartPenetrating)
	{
		Ground.bIsOpen = false;
		return Ground;
	}
	Ground.Height = Hit.ImpactPoint.Z;
	return Ground;
}

float FPurpleDeathTerrainProbe::GetStreetLevel(const FVector& Location) const
{
	using namespace PurpleDeathTerrainProbe;
	const UWorld* const World = M_World.Get();
	if (World == nullptr)
	{
		return Location.Z;
	}
	TArray<float, TInlineAllocator<RingPoints>> Heights;
	for (int32 Point = 0; Point < RingPoints; ++Point)
	{
		const float Angle = UE_TWO_PI * Point / RingPoints;
		const FVector OnRing = Location + FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.f) * RingRadiusCm;
		FHitResult Hit;
		if (World->LineTraceSingleByObjectType(Hit, OnRing + FVector(0.f, 0.f, RingUpCm),
		                                       OnRing - FVector(0.f, 0.f, RingDownCm),
		                                       FCollisionObjectQueryParams(ECC_WorldStatic), M_QueryParams))
		{
			Heights.Add(Hit.ImpactPoint.Z);
		}
	}
	if (Heights.IsEmpty())
	{
		return Location.Z;
	}
	// The lower middle: a roof or a lamp post over some of the points does not lift the street.
	Heights.Sort();
	return Heights[(Heights.Num() - 1) / 3];
}

float FPurpleDeathTerrainProbe::GetGroundAt(const FVector& Location) const
{
	constexpr float UpCm = 300.f;
	constexpr float DownCm = 2000.f;
	const UWorld* const World = M_World.Get();
	FHitResult Hit;
	if (World == nullptr || not World->LineTraceSingleByObjectType(Hit, Location + FVector(0.f, 0.f, UpCm),
	                                                               Location - FVector(0.f, 0.f, DownCm),
	                                                               FCollisionObjectQueryParams(ECC_WorldStatic),
	                                                               M_QueryParams))
	{
		return Location.Z;
	}
	return Hit.ImpactPoint.Z;
}
