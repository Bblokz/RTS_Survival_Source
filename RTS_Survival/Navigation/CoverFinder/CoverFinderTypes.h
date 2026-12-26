#pragma once

#include "CoreMinimal.h"
#include "CoverFinderTypes.generated.h"

namespace RTSCoverFinderConstants
{
	// An actor with this tag never gives cover, such as a body that soldiers burn from close by.
	inline const FName NoCoverActorTag(TEXT("NoCover"));
	inline constexpr float InfantryHeight = 180.0f;
	inline constexpr float StandingCoverHeightRatio = 0.8f;
	inline constexpr float StandingCoverHeight = InfantryHeight * StandingCoverHeightRatio;
	inline constexpr float LowerSupportProbeHeight = 30.0f;
	inline constexpr int32 SearchDirectionCount = 8;
	inline constexpr int32 ObservationChunkSize = 128;
	// Safety cap only: the millisecond budget is what paces a scan. A low cap made a large map's first scan take
	// minutes, during which no cover existed at all.
	inline constexpr int32 MaxWorldQueriesPerFrame = 16384;
	inline constexpr int32 MaxSampleLocations = 1000000;
	// A standing surface must be hit this squarely; a more slanted hit is probed again straight on.
	inline constexpr float MinimumStandingFaceAlignment = 0.8f;
	// Room left between a probing soldier's capsule and the surface it is aimed at.
	inline constexpr float ProbeSurfaceClearance = 15.0f;
	// Safety cap on aimed probes in one scan; thin obstacles and re-aimed hits share it.
	inline constexpr int32 MaxFocusedSamples = 200000;
	inline constexpr float SurfaceNormalSimilarity = 0.75f;
	inline constexpr float DuplicateNormalSimilarity = 0.85f;
	// Behind the face of prone cover nothing may rise above the soldier's line of fire for this far: that tells
	// a bump or a low object from the foot of a hillside or of a wall.
	inline constexpr float ProneCoverClearDepth = 120.0f;
	// A prone companion point lies this much further from the cover than the point it was placed beside.
	inline constexpr float ProneCompanionBackOffset = 30.0f;
	inline constexpr int32 ProneCompanionMaximumYawJitterDegrees = 15;
	// Cells in which a rescan of only the changed areas keeps or replaces cover. Coarse on purpose: a cell is
	// cheap to compare, and what changes in a match is a vehicle or a building, metres wide.
	inline constexpr float ChangedAreaCellSize = 800.0f;
	// A partial scan that would sample more than this share of the full scan samples everything instead.
	inline constexpr float ChangedAreaFullScanShare = 0.5f;
	// Most cells the changed areas of one scan may list, counted with overlaps; beyond it the scan samples
	// everything instead. Far above what a match changes between two scans (hundreds of cells), and low enough
	// that listing the cells never costs more than a short hitch, whatever bounds a body reports.
	inline constexpr int64 ChangedAreaMaximumCellCount = 1 << 20;
	// Cell coordinates stay within this, so cell counts fit in an int64 for any box.
	// Kept below 2^29: the engine's fast floor doubles the value before it converts, so 2^30 already wraps.
	inline constexpr int32 ChangedAreaMaximumCellCoordinate = 1 << 28;
}

/**
 * @brief Which part of the map an environment scan samples again. Cover found before in the cells it does not
 * sample is kept, so a scan after a wall breaks costs the area around the wall instead of the whole map.
 */
struct FCoverChangedAreaScan
{
	// False for a full scan: it samples everything and replaces all cover kept from earlier scans.
	bool bIsPartial = false;

	// A full scan that also works out what the partial merge would have published, and logs the difference.
	bool bVerifyPartialMerge = false;

	// Cells around bodies that appeared, moved or disappeared since the scan before.
	TSet<FIntPoint> ChangedCells;

	// Each partial scan also samples the cells of one refresh slot again, so kept cover never goes stale for
	// good (a navmesh change no body caused, for instance). Zero switches that off.
	int32 RefreshScanCount = 0;
	int32 RefreshSlot = 0;
};

/** Cover postures/actions produced by the geometry search. */
UENUM(BlueprintType)
enum class ERTSCoverType : uint8
{
	Crouch UMETA(DisplayName="Crouch"),
	StandingLeft UMETA(DisplayName="Standing - Peek Left"),
	StandingRight UMETA(DisplayName="Standing - Peek Right"),
	// A firing step in a trench: the soldier crouches below the edge and stands up in place to fire.
	TrenchStandUp UMETA(DisplayName="Trench - Stand Up"),
	// Lying behind something knee high: a bump in the ground or a low object. Fires from where it lies.
	Prone UMETA(DisplayName="Prone")
};

namespace RTSCoverTypes
{
	/** @return True for cover a soldier fires from without first stepping out or standing up. */
	inline bool GetFiresFromProtectedPose(const ERTSCoverType CoverType)
	{
		return CoverType == ERTSCoverType::Crouch || CoverType == ERTSCoverType::Prone;
	}
}

/**
 * @brief A class-agnostic infantry cover position published by the world cover service.
 * The normal points away from the protecting surface and toward the infantry position.
 */
USTRUCT(BlueprintType)
struct FRTSCoverPoint
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category="Cover")
	int64 PointId = 0;

	UPROPERTY(BlueprintReadOnly, Category="Cover")
	FVector Location = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category="Cover")
	FVector CoverNormal = FVector::ForwardVector;

	UPROPERTY(BlueprintReadOnly, Category="Cover")
	ERTSCoverType CoverType = ERTSCoverType::Crouch;

	// Zero identifies geometry-discovered cover; authored providers use their subsystem registration ID.
	uint64 ProviderRegistrationId = 0;

	// Game-thread registry handle for the actor whose collision produced this point; zero is terrain or unknown.
	uint64 BlockingProviderHandle = 0;

	// Non-zero when the point lies around a thin obstacle such as a pole or a tree trunk. Such an obstacle has
	// points on every side, but only room for ThinObstacleCapacity soldiers at a time.
	uint32 ThinObstacleId = 0;
	uint8 ThinObstacleCapacity = 0;

	// Set for cover read from a socket of an actor whose class asks for it: Location is where the soldier
	// walks to and is put back when he leaves, SnapLocation is the socket, off the navmesh, where he holds.
	bool bSnapSoldierToSocket = false;
	FVector SnapLocation = FVector::ZeroVector;

	// The soldier holding this point crews an emplacement there (FRTSActorCoverSocket::bIsEmplacementOperatorSlot).
	bool bIsEmplacementOperatorSlot = false;
	TWeakObjectPtr<class ARTSTrenchModification> Emplacement;

	// Where a soldier holding the point has his feet.
	FVector GetHoldLocation() const { return bSnapSoldierToSocket ? SnapLocation : Location; }
};

/**
 * @brief Defines one designer-authored point relative to the owning cover-provider actor.
 * Local rotation's positive X axis is the cover normal pointing from the surface toward the infantry.
 */
USTRUCT(BlueprintType)
struct FRTSLocalCoverPoint
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cover")
	FTransform LocalTransform = FTransform::Identity;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cover")
	ERTSCoverType CoverType = ERTSCoverType::Crouch;
};

/** The parts of a socket name that mark each kind of cover on an actor whose cover is read from its sockets. */
struct FCoverSocketNameParts
{
	FString Trench;
	FString Crouch;
	FString StandingLeft;
	FString StandingRight;
	FString Prone;
};

/** Performance totals for the latest completed cover scan. */
USTRUCT(BlueprintType)
struct FRTSCoverFinderPerformance
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category="Cover|Performance")
	int32 PlannedSampleCount = 0;

	UPROPERTY(BlueprintReadOnly, Category="Cover|Performance")
	int32 ProjectedSampleCount = 0;

	UPROPERTY(BlueprintReadOnly, Category="Cover|Performance")
	int32 WorldQueryCount = 0;

	UPROPERTY(BlueprintReadOnly, Category="Cover|Performance")
	int32 CoverPointCount = 0;

	UPROPERTY(BlueprintReadOnly, Category="Cover|Performance")
	int32 RawCandidateCount = 0;

	UPROPERTY(BlueprintReadOnly, Category="Cover|Performance")
	int32 StandingSurfaceDirectionCount = 0;

	UPROPERTY(BlueprintReadOnly, Category="Cover|Performance")
	int32 StandingOpeningCount = 0;

	UPROPERTY(BlueprintReadOnly, Category="Cover|Performance")
	int32 ValidatedStandingGapCount = 0;

	UPROPERTY(BlueprintReadOnly, Category="Cover|Performance")
	float TotalGameThreadMilliseconds = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category="Cover|Performance")
	float AverageGameThreadMillisecondsPerSamplingFrame = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category="Cover|Performance")
	float MaximumGameThreadMillisecondsInOneSamplingFrame = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category="Cover|Performance")
	float WorkerMilliseconds = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category="Cover|Performance")
	float WallClockMilliseconds = 0.0f;
};

/** Lightweight game-thread totals for staggered squad cover decisions. */
USTRUCT(BlueprintType)
struct FRTSTacticalCoverPerformance
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category="Cover|Performance")
	int32 RegisteredUnitCount = 0;

	UPROPERTY(BlueprintReadOnly, Category="Cover|Performance")
	int32 ReservedPointCount = 0;

	UPROPERTY(BlueprintReadOnly, Category="Cover|Performance")
	int32 UnitUpdatesLastFrame = 0;

	UPROPERTY(BlueprintReadOnly, Category="Cover|Performance")
	int32 CandidateChecksLastFrame = 0;

	UPROPERTY(BlueprintReadOnly, Category="Cover|Performance")
	int32 FiringLaneTracesLastFrame = 0;

	UPROPERTY(BlueprintReadOnly, Category="Cover|Performance")
	int32 FiringLaneRejectionsLastFrame = 0;

	UPROPERTY(BlueprintReadOnly, Category="Cover|Performance")
	float GameThreadMillisecondsLastFrame = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category="Cover|Performance")
	float MaximumGameThreadMilliseconds = 0.0f;
};

/** Plain copied settings used by both the game thread and worker. */
struct FCoverFinderSettingsSnapshot
{
	float SearchGridSpacing = 200.0f;
	float MinimumCrouchCoverHeight = 90.0f;
	float MaximumCoverSearchDistance = 175.0f;
	// How far the knee probe of a grid position looks along the grid axes. Longer than the search distance when
	// a wall on a grid line would otherwise be out of reach of the rows beside it; equal to it switches that off.
	float GridAxisLookDistance = 175.0f;
	float StandingPeekGapWidth = 110.0f;
	float StandingPeekEdgeInset = 25.0f;
	float CoverPointSpacing = 90.0f;
	float GameThreadBudgetMilliseconds = 0.35f;
	float AgentRadius = 42.0f;
	float AgentHeight = RTSCoverFinderConstants::InfantryHeight;
	float SurfaceDistanceTolerance = 100.0f;
	float StandingSpaceRadius = 25.0f;
	float StandingSpaceHeight = 150.0f;
	float StandingSpaceFloorClearance = 60.0f;
	float ThinObstacleMaximumWidth = 300.0f;
	int32 ThinObstacleRingSampleCount = 8;
	int32 ThinObstacleRefreshScanCount = 6;
	float ThinObstacleWidthPerSoldier = 70.0f;
	float OpenFrameCoverStandOff = 60.0f;
	int32 OpenFramePointsPerObstacle = 3;
	bool bFindOpenFrameCover = true;
	bool bProbeThinObstacles = true;
	bool bReaimSlantedHits = true;

	// Prone cover: something at knee height that tops out below ProneCoverMaximumHeight.
	float ProneCoverMaximumHeight = 60.0f;
	// Upward part of the surface normal above which a face is too gentle a slope to hide behind.
	float ProneCoverMaximumFaceNormalZ = 0.9f;
	float ProneCoverStandOff = 90.0f;
	// Generated prone points keep at least this distance from each other, whichever way they face.
	float ProneCoverPointSpacing = 500.0f;
	float ProneCompanionOffset = 170.0f;
	int32 ProneCompanionChancePercent = 15;
	bool bFindProneCover = true;
};

/**
 * @brief A probe position that looks at one chosen spot instead of in the eight fixed grid directions.
 * Used where the grid cannot be trusted to hit a surface squarely: around thin obstacles such as tree trunks,
 * and in front of a surface that a grid probe only grazed.
 */
struct FCoverFocusedSample
{
	// Where the soldier would stand; still has to be projected onto the navmesh.
	FVector Location = FVector::ZeroVector;

	// The probe looks from the projected location toward this spot.
	FVector AimLocation = FVector::ZeroVector;

	// Non-zero for a probe of a thin obstacle's ring: its result is kept for that obstacle and reused by the
	// following scans instead of probing the ring again.
	uint32 ObstacleCacheId = 0;

	// Only some probes of a ring may publish open-frame cover, so a hedgehog does not get a point on every side.
	bool bMayFindOpenFrameCover = false;

	// The grid position whose probe asked for this one. A rescan of only changed areas keeps or replaces the
	// cover of a grid position together with that of the aimed probes it asked for.
	FVector OriginLocation = FVector::ZeroVector;

	// Set for the probes of a ring and for those a ring probe asked for: their cover is kept per obstacle.
	bool bFromThinObstacleRing = false;
};

/** One horizontal trace result copied without any UObject or physics-scene ownership. */
struct FCoverTraceObservation
{
	FVector ImpactNormal = FVector::ZeroVector;
	float Distance = 0.0f;
	uint64 BlockingProviderHandle = 0;
	bool bBlockingHit = false;
};

/** All height and side-clearance evidence collected in one search direction. */
struct FCoverDirectionalObservation
{
	FVector SearchDirection = FVector::ForwardVector;
	FCoverTraceObservation LowerTrace;
	FCoverTraceObservation CrouchTrace;
	FCoverTraceObservation StandingTrace;
	FVector LeftCoverLocation = FVector::ZeroVector;
	FVector RightCoverLocation = FVector::ZeroVector;
	bool bLeftGapOpen = false;
	bool bRightGapOpen = false;

	// Set for an open-frame obstacle such as a tank hedgehog: its beams give crouch cover although they are no
	// single surface from knee to crouch height. The soldier crouches at OpenFrameCoverLocation, a little way
	// off the frame. Only looked for when the regular height probes found no cover in this direction.
	FVector OpenFrameCoverLocation = FVector::ZeroVector;
	uint64 OpenFrameProviderHandle = 0;
	bool bOpenFrameCover = false;

	// Probe at the height a prone soldier fires over; only made where the lower trace hit something that is
	// no crouch cover. ProneCoverLocation is where the soldier lies, set once the game thread found room there.
	FCoverTraceObservation ProneFireOverTrace;
	FVector ProneCoverLocation = FVector::ZeroVector;
	bool bHasProneLyingSpace = false;
};

/** World-query evidence for one navigable infantry position. */
struct FCoverProbeObservation
{
	FVector ProjectedLocation = FVector::ZeroVector;
	TArray<FCoverDirectionalObservation> DirectionalObservations;

	// Planned grid position this observation belongs to; see FCoverFocusedSample::OriginLocation.
	FVector OriginLocation = FVector::ZeroVector;
	bool bFromThinObstacleRing = false;
};
