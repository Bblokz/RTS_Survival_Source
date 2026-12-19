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
 * Dormant unless the game is launched with -HostVisibilityGrid or a person drives a player slot other than
 * player 1 (SetIsHumanPlayer): no cells, no timer, and every query answers "not active".
 * The command-line switch alone only fills the grid; gameplay reads it (FRTSHostVisibilityReads) only while a
 * second person plays. The fog on screen stays as it is either way.
 * While active the grid is rebuilt on a timer from the fog manager's participants; a map without a fog manager
 * keeps an empty grid. Between turning on (or losing the fog manager) and the next rebuild the grid has no picture:
 * GetHasPicture is false and TryGetMaskAtLocation has no answer. Game thread only.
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

	/**
	 * @return The subsystem of this world while gameplay there reads its grid (active and a person drives a slot
	 * other than player 1), otherwise null. With no such world in the process this is one test of a flag.
	 */
	static const URTSHostVisibilitySubsystem* GetIfReadByGameplay(const UObject* WorldContextObject);

	/** @return Whether the game was launched with a switch that turns the grid on; read from the command line once. */
	static bool GetIsRequestedOnCommandLine();

	bool GetIsActive() const { return bM_IsActive; }

	/** @return Whether gameplay in this world reads the grid: active and a person drives a slot other than player 1. */
	bool GetIsReadByGameplay() const { return bM_HasEnabledReads; }

	/**
	 * @return Whether the published cells hold a picture of this world: rebuilt at least once since the grid was
	 * turned on, from a fog manager that still exists.
	 */
	bool GetHasPicture() const;

	/**
	 * @brief Stops the grid and starts it again, as happens between the last second person leaving and the next
	 * one joining a game without the command-line switch: the picture is dropped and the next rebuild brings a
	 * fresh one. Does nothing while the grid is not active. The map test of the reads calls it.
	 */
	void RestartGrid();

	/**
	 * @brief Tells the host whether a person drives this player slot. The first such slot turns the grid on and
	 * makes gameplay read it; when the last one leaves, gameplay goes back to the fog on screen and the grid stops
	 * unless the command line asked for it.
	 * @param Player Slot 2..MaxPlayers; player 1 is driven by a person in every game and is ignored here.
	 * @param bIsHuman Whether a person drives the slot from now on.
	 */
	void SetIsHumanPlayer(int32 Player, bool bIsHuman);

	/** @return Bits of the slots other than player 1 that a person drives in this world. */
	uint8 GetOtherHumanPlayersMask() const { return M_OtherHumanPlayersMask; }

	/** @return Bits of every slot a person drives in this world, player 1 included. */
	uint8 GetHumanPlayersMask() const;

	/** @return Factor on every vision radius in the last rebuild (console variable RTS.HostVisibility.RadiusScale). */
	float GetRadiusScale() const { return M_RadiusScale; }

	/** @return Bits of the players that see this spot as of the last rebuild; zero while dormant or off the map. */
	uint8 GetMaskAtLocation(const FVector& Location) const;

	/**
	 * @brief GetMaskAtLocation for callers that must tell "nobody sees this spot" from "the grid cannot say".
	 * @param OutMask Bits of the players that see the spot; only set when true is returned.
	 * @return False while the grid has no picture (GetHasPicture) and for a spot outside the map square.
	 */
	bool TryGetMaskAtLocation(const FVector& Location, uint8& OutMask) const;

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
	friend struct FRTSVisionBindings;
	// Allocates the cells once the fog manager is found and starts the rebuild timer.
	void Activate();
	// Stops the rebuild timer and drops the picture; the cells stay allocated.
	void Deactivate();
	// Nobody sees anything and GetHasPicture is false until the next rebuild.
	void ClearPicture();
	// Makes FRTSHostVisibilityReads follow the worlds that read their grid: this one does while its grid is active
	// and a second person plays.
	void PublishReadsState();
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
	// Whether the published cells were stamped since the grid was turned on and the fog manager was found.
	bool bM_HasPicture = false;
	// Whether gameplay in this world reads the grid; FRTSHostVisibilityReads is on while any world has this set.
	bool bM_HasEnabledReads = false;
	uint8 M_OtherHumanPlayersMask = 0;
	float M_RadiusScale = 1.f;
	int32 M_RebuildCount = 0;
	double M_LastRebuildMicroseconds = 0.0;
	double M_MaxRebuildMicroseconds = 0.0;
	double M_TotalRebuildMicroseconds = 0.0;

	// Worlds with an active grid in this process; lets GetIfActive answer without looking up the world.
	static int32 M_NumActiveGrids;
};
