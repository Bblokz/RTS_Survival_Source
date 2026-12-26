// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WarsawConvoyRoute.h"

#include "RTS_Survival/Missions/Warsaw/WarsawEngine.h"

AWarsawConvoyRoute::AWarsawConvoyRoute()
{
	Timing.bStartOnBeginPlay = false;
	Timing.FirstConvoyDelay = 0.f;
	Timing.Repeat = EEnemyWaveSpawnerRepeat::Once;
}

void AWarsawConvoyRoute::Prepare(const EWarsawRoad InRoad, const int32 InNumber, const TArray<FVector>& Path,
                                 const int32 GuardTier, UConvoyDefinition* const InDefinition)
{
	M_Road = InRoad;
	M_Number = InNumber;
	RouteId = FName(*FString::Printf(TEXT("Warsaw_%d"), InNumber));
	Definition = InDefinition;
	RoutePoints.Reset();
	for (const FVector& Point : Path)
	{
		RoutePoints.Add(Point - Path[0]);
	}
	Escort.GuardTierNewToRTS = GuardTier;
	Escort.GuardTierNormal = GuardTier;
	Escort.GuardTierHard = GuardTier;
	Escort.GuardTierBrutal = GuardTier;
}
