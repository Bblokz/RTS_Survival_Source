// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "UObject/ObjectKey.h"
#include "HostVisibilityGridCompareSubsystem.generated.h"

/** @brief Where a fog participant stood when it last joined the fog or moved by more than a grid cell. */
struct FHostVisibilityCompareTrack
{
	FVector2D AnchorLocation = FVector2D::ZeroVector;
	// Game seconds of joining the fog or of the last move past a cell from the anchor.
	float LastChangeSeconds = 0.f;
	// Sample that last saw the participant; tracks of participants that left are dropped.
	int32 LastSeenSample = INDEX_NONE;
};

/**
 * @brief Shadow comparison of the host's CPU visibility grid with what the fog on screen decided: launch any map
 * with -HostVisibilityGridCompare (needs a renderer, so -RenderOffscreen when headless). Once per game second it
 * compares, for every unit the fog hides and shows, "shown" with "a player-1-friendly bit in the grid", and for
 * every unit of player 1 the enemy-vision tag with "a bit of another player in the grid".
 * A mismatch counts as edge (the unit stands at the rim of the deciding vision circle), stale (the unit or that
 * source just joined or moved) or gross. Logs one RTS_HOST_VIS_COMPARE line every ten game seconds and when the
 * world ends, and a GROSS line for the first gross mismatches.
 * It only reads: it spawns nothing, does not start, pause or quit the game and changes no unit.
 */
UCLASS()
class UHostVisibilityGridCompareSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

private:
	void TakeSample(const float NowSeconds);
	/**
	 * @brief Notes where the participant stands and whether it joined or moved lately.
	 * @return Whether it joined the fog or moved past a grid cell within the stale window.
	 */
	bool UpdateTrackAndGetIsRecentlyChanged(const UObject& FowComponent, const FVector2D& Location,
	                                        const float NowSeconds, const float CellSize);
	void DropTracksOfLeftParticipants();
	void LogSummary() const;

	// Per fog component that participates in the fog.
	TMap<FObjectKey, FHostVisibilityCompareTrack> M_Tracks;

	int64 M_Samples = 0;
	int64 M_Matches = 0;
	int64 M_EdgeMismatches = 0;
	int64 M_StaleMismatches = 0;
	int64 M_GrossMismatches = 0;
	int32 M_GrossDetailsLogged = 0;
	int32 M_SampleIndex = 0;
	float M_LastSampleSeconds = -1.f;
	float M_LastSummarySeconds = 0.f;

	// Read from the grid at every sample; the grid may be gone when the last summary is logged.
	int32 M_GridSources = 0;
	double M_RebuildMicrosecondsAverage = 0.0;
	double M_RebuildMicrosecondsMax = 0.0;
	bool bM_HasLoggedMissingGrid = false;
};
