// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CoopParisFireLine.h"

#if RTS_WITH_MAP_TESTS

#include "RTS_Survival/Game/Coop/Paris/CoopParisEngine.h"

#include "NavigationSystem.h"
#include "RTS_Survival/Utils/CollisionSetup/RTSPlayerCollision.h"

namespace CoopParisFireLinePrivate
{
	constexpr double GunHeightCm = 180.0;
	constexpr double TargetHeightCm = 150.0;
	// Two tanks side by side, with room to turn.
	constexpr double ApartCm = 900.0;

	struct FPlace
	{
		FVector Location = FVector::ZeroVector;
		double Turn = 0.0;
	};
}

bool CoopParisFireLine::GetIsClear(const UWorld& World, const FVector& From, const AActor& Target, const uint8 Player)
{
	using namespace CoopParisFireLinePrivate;
	FCollisionQueryParams Query(SCENE_QUERY_STAT(CoopParisFireLine), false);
	FRTSPlayerCollision::ApplyWeaponIgnoreMask(Query, Player);
	FHitResult Hit;
	const bool bIsStopped = World.LineTraceSingleByChannel(Hit, From + FVector::UpVector * GunHeightCm,
	                                                       Target.GetActorLocation() + FVector::UpVector * TargetHeightCm,
	                                                       FRTSPlayerCollision::GetWeaponTraceChannel(Player), Query);
	const AActor* const Struck = Hit.GetActor();
	return not bIsStopped || Struck == &Target || (IsValid(Struck) && Struck->IsAttachedTo(&Target));
}

TArray<FVector> CoopParisFireLine::FindPlaces(const UWorld& World, const AActor& Target, const FVector& From, const uint8 Player,
                                              const int32 Count)
{
	using namespace CoopParisFireLinePrivate;
	// Near enough for every tank gun, and outside the reach of the root scythes.
	const double Distances[] = {3000.0, 3800.0, 4600.0};
	constexpr double TurnStep = 10.0;
	constexpr double HalfTurn = 180.0;
	const FVector Extent(200.0, 200.0, 600.0);
	const UNavigationSystemV1* const Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(&World);
	const FVector Middle = Target.GetActorLocation();
	const FVector Side = (From - Middle).GetSafeNormal2D();
	TArray<FPlace> Open;
	for (double Turn = -HalfTurn; IsValid(Navigation) && Turn < HalfTurn; Turn += TurnStep)
	{
		for (const double Distance : Distances)
		{
			FNavLocation Spot;
			const FVector Wanted = Middle + FRotator(0.0, Turn, 0.0).RotateVector(Side) * Distance;
			if (Navigation->ProjectPointToNavigation(Wanted, Spot, Extent) && GetIsClear(World, Spot.Location, Target, Player))
			{
				Open.Add({Spot.Location, FMath::Abs(Turn)});
			}
		}
	}
	Open.StableSort([](const FPlace& One, const FPlace& Other) { return One.Turn < Other.Turn; });
	TArray<FVector> Places;
	for (const FPlace& Place : Open)
	{
		const bool bIsApart = not Places.ContainsByPredicate([&Place](const FVector& Taken)
		{
			return FVector::Dist2D(Taken, Place.Location) < ApartCm;
		});
		if (bIsApart && Places.Num() < Count)
		{
			Places.Add(Place.Location);
		}
	}
	return Places;
}

#endif
