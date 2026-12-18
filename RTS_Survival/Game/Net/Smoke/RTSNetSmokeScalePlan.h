// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Game/Net/Smoke/RTSNetSmokeScaleLines.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

class ACPPController;
class ARTSAsyncSpawner;
class UNavigationSystemV1;
class UWorld;

/**
 * @brief Host: where the units of the scale drive (RTSNetSmokeScaleDrive.h) stand and when they march. Finds
 * the two blocks on the navigation mesh, each where it has room for its units and no unit of another player
 * is within the safe distance (RTSNetSmokeDriveSite.h: the best place of a grid over the whole map, so the
 * site does not hang on where the game put the host's camera), puts the host's camera on the near block, plans
 * the vehicles and the first squads on their free spots and adds squads later until the soldiers asked for
 * are there. Spawns and orders nothing itself.
 */
struct FRTSNetSmokeScalePlan
{
	// Each unit gets a new place this often, at its own moment within the period.
	static constexpr double OrderPeriodSeconds = 5.0;

	/** The free spots of one part of a block, nearest to its middle first, and how many are taken. */
	struct FPart
	{
		FVector Middle = FVector::ZeroVector;
		FVector2D HalfSize = FVector2D::ZeroVector;
		TArray<FVector> Spots;
		int32 NumTaken = 0;
	};

	// Shared with the spawn callbacks, which may come after the world went away.
	TSharedPtr<TArray<FRTSNetSmokeScaleUnit>> Units;
	FPart NearVehicles;
	FPart NearSquads;
	FPart FarVehicles;
	FPart FarSquads;
	double StartSeconds = 0.0;
	double MarchStartSeconds = 0.0;
	double MarchEndSeconds = 0.0;
	int32 SoldiersWanted = 0;
	int32 VehiclesWanted = 0;
	int32 NumSquadsPlanned = 0;
	bool bFight = false;

	/**
	 * @brief Reads the numbers asked for on the command line, finds the blocks and plans the first units.
	 * Writes the SCALEDRIVE started line.
	 * @param OutFailReason Why not, as one word for the log.
	 * @return False when nothing could be planned.
	 */
	bool Make(UWorld& World, const ACPPController& Controller, UNavigationSystemV1& NavigationSystem,
	          const ARTSAsyncSpawner& Spawner, double NowSeconds, const TCHAR*& OutFailReason);

	/**
	 * @brief Adds squads until the soldiers asked for are there, from how many a squad turned out to have.
	 * Writes a SCALEDRIVE top_up line.
	 */
	void TopUpSquads(const ARTSAsyncSpawner& Spawner, int32 Round, double NowSeconds);

private:
	bool PlanUnit(const ARTSAsyncSpawner& Spawner, FPart& Part, const FTrainingOption& Option, int32 OwningPlayer,
	              bool bIsVehicle, bool bIsFar);
	int32 PlanVehicles(const ARTSAsyncSpawner& Spawner, int32 NumWanted);
	int32 PlanSquads(const ARTSAsyncSpawner& Spawner, int32 NumWanted);
};

#endif // RTS_WITH_MAP_TESTS
