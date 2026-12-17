// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/TimerHandle.h"
#include "RTSVisibilityGrid.h"
#include "Subsystems/WorldSubsystem.h"

#include "RTSHostVisibilitySubsystem.generated.h"

class AFowManager;

/**
 * @brief What every player sees, worked out on the CPU from the vision circles of the fog manager's participants:
 * the picture a host needs of players whose screen it cannot read. Circles only, no line of sight, like the fog.
 * Dormant unless the game is launched with -HostVisibilityGrid: no cells, no timer, and every query answers
 * "not active". The fog on screen and everything that reads it stay as they are either way.
 * While active the grid is rebuilt on a timer from the fog manager's participants; a map without a fog manager
 * keeps an empty grid. Game thread only.
 */
UCLASS()
class URTSHostVisibilitySubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;

	/**
	 * @return The subsystem of this world while its grid is active, otherwise null. With no active grid in the
	 * process this is one test of a counter.
	 */
	static const URTSHostVisibilitySubsystem* GetIfActive(const UObject* WorldContextObject);

	/** @return Whether the game was launched with a switch that turns the grid on; read from the command line once. */
	static bool GetIsRequestedOnCommandLine();

	bool GetIsActive() const { return bM_IsActive; }

	/** @return Bits of the players that see this spot as of the last rebuild; zero while dormant or off the map. */
	uint8 GetMaskAtLocation(const FVector& Location) const;

	/** @return Whether the player or one of its allies sees this spot as of the last rebuild. */
	bool GetIsLocationVisibleToPlayer(const FVector& Location, int32 Player) const;

	/** @return Side of one grid cell in cm; zero until the fog manager was found. */
	float GetCellSize() const { return M_PublishedGrid.GetCellSize(); }

	/** @return Vision circles stamped in the last rebuild. */
	int32 GetSourceCount() const { return M_VisionSources.Num(); }

	/** @return Rebuilds so far; a spot's mask is at most one rebuild interval old. */
	int32 GetRebuildCount() const { return M_RebuildCount; }

	/** @return Microseconds the last rebuild took. */
	double GetLastRebuildMicroseconds() const { return M_LastRebuildMicroseconds; }
	double GetMaxRebuildMicroseconds() const { return M_MaxRebuildMicroseconds; }
	/** @return Microseconds of all rebuilds so far together. */
	double GetTotalRebuildMicroseconds() const { return M_TotalRebuildMicroseconds; }

private:
	// Allocates the cells once the fog manager is found and starts the rebuild timer.
	void Activate();
	void RebuildGrid();
	/** @return Whether the grids have their cells; sizes them from the fog manager's map once it exists. */
	bool EnsureGridsFitFogManager();

	// Stamped by RebuildGrid, then swapped with the published grid.
	FRTSVisibilityGrid M_BuildGrid;
	// What the queries read: complete at any moment.
	FRTSVisibilityGrid M_PublishedGrid;
	// Kept between rebuilds so a rebuild allocates nothing once it has grown to the number of sources.
	TArray<FRTSVisionSource> M_VisionSources;

	TWeakObjectPtr<AFowManager> M_FowManager;
	FTimerHandle M_RebuildTimerHandle;

	bool bM_IsActive = false;
	int32 M_RebuildCount = 0;
	double M_LastRebuildMicroseconds = 0.0;
	double M_MaxRebuildMicroseconds = 0.0;
	double M_TotalRebuildMicroseconds = 0.0;

	// Worlds with an active grid in this process; lets GetIfActive answer without looking up the world.
	static int32 M_NumActiveGrids;
};
