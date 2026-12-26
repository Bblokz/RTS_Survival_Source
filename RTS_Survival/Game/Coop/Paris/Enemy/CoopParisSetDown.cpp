// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CoopParisSetDown.h"

#include "RTS_Survival/Game/Coop/Paris/CoopParisEngine.h"

#include "NavigationData.h"

namespace CoopParisSetDownPrivate
{
	// Names in the project settings of the navigation system.
	const FName OnFootAgent(TEXT("Character"));
	const FName VehicleAgent(TEXT("MediumTank"));
	// A squad appears within a few metres around its place.
	constexpr double SquadRoomCm = 300.0;
	constexpr int32 PlacesAround = 8;
	// Close enough that a soldier is not moved through a wall.
	const FVector PlaceExtent(100.0, 100.0, 250.0);
	// As the orders of the Soviets project their targets.
	const FVector WideExtent(600.0, 600.0, 2000.0);
	constexpr double RingStepCm = 300.0;
	constexpr int32 Rings = 12;
	constexpr int32 PlacesPerRing = 12;
	constexpr int32 MostWays = 12;
	// The limit of the project is made for orders; a way across the whole map needs more.
	constexpr uint32 MostSearchNodes = 65535;
	constexpr double FullCircle = 360.0;

	FVector GetOutward(const int32 Index, const int32 Count)
	{
		return FRotator(0.0, FullCircle * Index / Count, 0.0).Vector();
	}
}

FCoopParisSetDown::FCoopParisSetDown(const UWorld& World, const bool bIsOnFoot, const FVector& Goal)
	: M_World(&World)
{
	using namespace CoopParisSetDownPrivate;
	M_RoomCm = bIsOnFoot ? SquadRoomCm : 0.0;
	M_WaysLeft = MostWays;
	const UNavigationSystemV1* const Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(&World);
	if (not IsValid(Navigation))
	{
		return;
	}
	M_Navigation = Navigation;
	M_Ground = Navigation->GetNavDataForAgentName(bIsOnFoot ? OnFootAgent : VehicleAgent);
	FVector GoalGround;
	if (Project(Goal, WideExtent, GoalGround))
	{
		M_Goal = GoalGround;
	}
}

bool FCoopParisSetDown::GetIsValidGround() const
{
	// Silent: before the navmesh is there nothing can be said, and the caller has a place of its own.
	return M_World.IsValid() && M_Navigation.IsValid() && M_Ground.IsValid();
}

bool FCoopParisSetDown::Project(const FVector& Place, const FVector& Extent, FVector& OutGround) const
{
	FNavLocation Found;
	if (not GetIsValidGround() || not M_Navigation->ProjectPointToNavigation(Place, Found, Extent, M_Ground.Get()))
	{
		return false;
	}
	OutGround = Found.Location;
	return true;
}

int32 FCoopParisSetDown::CountClosedPlaces(const FVector& Place, const double RadiusCm) const
{
	using namespace CoopParisSetDownPrivate;
	int32 Closed = 0;
	for (int32 Index = 0; Index < PlacesAround; ++Index)
	{
		FVector Ground;
		Closed += Project(Place + GetOutward(Index, PlacesAround) * RadiusCm, PlaceExtent, Ground) ? 0 : 1;
	}
	return Closed;
}

bool FCoopParisSetDown::GetHasWay(const FVector& From) const
{
	if (not GetIsValidGround() || not M_Goal.IsSet())
	{
		return false;
	}
	FPathFindingQuery Query(M_World.Get(), *M_Ground, From, M_Goal.GetValue());
	Query.SetAllowPartialPaths(false);
	if (Query.QueryFilter.IsValid())
	{
		const FSharedNavQueryFilter Filter = Query.QueryFilter->GetCopy();
		Filter->SetMaxSearchNodes(CoopParisSetDownPrivate::MostSearchNodes);
		Query.QueryFilter = Filter;
	}
	return M_Navigation->TestPathSync(Query);
}

TOptional<FVector> FCoopParisSetDown::Check(const FVector& Place)
{
	using namespace CoopParisSetDownPrivate;
	FVector Ground;
	if (M_WaysLeft <= 0 || not Project(Place, FVector(PlaceExtent.X, PlaceExtent.Y, WideExtent.Z), Ground))
	{
		return {};
	}
	if (M_RoomCm > 0.0 && CountClosedPlaces(Ground, M_RoomCm) > 0)
	{
		return {};
	}
	--M_WaysLeft;
	return GetHasWay(Ground) ? Ground : TOptional<FVector>();
}

TOptional<FVector> FCoopParisSetDown::Find(const FVector& Wanted)
{
	return Choose(Wanted, [this](const FVector& Place) { return Check(Place); });
}

TOptional<FVector> FCoopParisSetDown::Choose(const FVector& Wanted,
                                             const TFunctionRef<TOptional<FVector>(const FVector&)> CheckPlace)
{
	using namespace CoopParisSetDownPrivate;
	if (const TOptional<FVector> Ground = CheckPlace(Wanted); Ground.IsSet())
	{
		return Ground;
	}
	for (int32 Try = 0; Try < Rings * PlacesPerRing; ++Try)
	{
		const double RadiusCm = RingStepCm * (Try / PlacesPerRing + 1);
		const FVector Place = Wanted + GetOutward(Try % PlacesPerRing, PlacesPerRing) * RadiusCm;
		if (const TOptional<FVector> Ground = CheckPlace(Place); Ground.IsSet())
		{
			return Ground;
		}
	}
	return {};
}
