// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WarsawTruckWay.h"

#include "Engine/World.h"
#include "RTS_Survival/Enemy/Convoy/ConvoyRoute.h"

bool WarsawTruckWay::Find(const UWorld* World, const FVector& From, const FVector& Goal, TArray<FVector>& OutWay)
{
	OutWay.Reset();
	FVector Start;
	FVector End;
	if (not UConvoyRouteLibrary::ProjectToVehicleNavmesh(World, From, Start)
		|| not UConvoyRouteLibrary::ProjectToVehicleNavmesh(World, Goal, End))
	{
		return false;
	}
	const bool bIsReached = UConvoyRouteLibrary::FindChainedVehiclePath(World, Start, End, OutWay);
	OutWay.Insert(From, 0);
	return bIsReached;
}
