#pragma once
#include "CoreMinimal.h"
#include "RTS_Survival/Navigation/CoverFinder/CoverCombatScoring.h"
#include "RTS_Survival/Navigation/CoverFinder/CoverFinderTypes.h"
#include "RTS_Survival/Navigation/CoverFinder/CoverSocketSource.h"
#include "RTS_Survival/Navigation/CoverFinder/CoverFinderWorker.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#if RTS_WITH_MAP_TESTS
#include "RTS_Survival/Navigation/CoverFinder/Tests/CoverCombatTestScenario.h"
#include "RTS_Survival/Navigation/CoverFinder/Tests/CoverCountTestScenario.h"
#include "RTS_Survival/Navigation/CoverFinder/Tests/CoverTestScenario.h"
#include "RTS_Survival/Navigation/CoverFinder/Tests/CoverStressPerfScenario.h"
#include "RTS_Survival/Navigation/CoverFinder/Tests/CoverStressTestScenario.h"
#include "RTS_Survival/Navigation/CoverFinder/Tests/CoverRuntimeTrenchTestScenario.h"
#include "RTS_Survival/Navigation/CoverFinder/Tests/CoverTrenchTestScenario.h"
#include "RTS_Survival/Units/Squads/Tests/SquadPerfScenario.h"
#include "RTS_Survival/RTSComponents/MedicComponent/Tests/MedicHealTestScenario.h"
#include "RTS_Survival/Units/Squads/Tests/SquadMarchTestScenario.h"
#include "RTS_Survival/Units/Squads/Tests/SquadRetreatDeathTestScenario.h"
#include "RTS_Survival/Units/Tanks/Tests/VehicleAvoidanceScenario.h"
#include "RTS_Survival/Units/Tanks/Tests/AlliedVehiclePassageScenario.h"
#include "RTS_Survival/Buildings/FieldTrench/Tests/TrenchRampCrossingScenario.h"
#include "RTS_Survival/Weapons/SmallArmsProjectileManager/Tests/TraceImpactVfxPerfScenario.h"
#include "RTS_Survival/Buildings/BuildingExpansion/B4HowitzerPit/Tests/B4HowitzerTestScenario.h"
#include "RTS_Survival/Buildings/BuildingExpansion/GunPit/Tests/GunPitTestScenario.h"
#include "RTS_Survival/Utils/RTSMapTests/RedLine/RedLineTourScenario.h"
#endif
#include "Subsystems/WorldSubsystem.h"
#include "CoverFinderWorldSubsystem.generated.h"

struct FNavLocation;

class ANavigationData;
class ASquadUnit;
class IConsoleObject;
class UPrimitiveComponent;
struct FOverlapResult;
class UNavigationSystemV1;
class URTSCoverFinderDeveloperSettings;
class UInfantryStressBehaviour;
class UAnimMontage;
class UAnimSequenceBase;

enum class ECoverFinderScanState : uint8
{
	Idle,
	WaitingForPlan,
	SamplingWorld,
	WaitingForWorker
};

enum class ECoverFinderScanDomain : uint8
{
	Landscape,
	Environment
};

enum class ECoverFinderTraceDomain : uint8
{
	ActiveScan,
	AllCoverProviders
};

/** Identifies one obstacle; instances of an instanced mesh share a component and differ by their index. */
struct FCoverObstacleKey
{
	TWeakObjectPtr<const UPrimitiveComponent> Component;
	int32 ItemIndex = INDEX_NONE;

	bool operator==(const FCoverObstacleKey& Other) const
	{
		return Component == Other.Component && ItemIndex == Other.ItemIndex;
	}

	friend uint32 GetTypeHash(const FCoverObstacleKey& Key)
	{
		return HashCombine(GetTypeHash(Key.Component), GetTypeHash(Key.ItemIndex));
	}
};

/** One scanned body as the last environment scan saw it. */
struct FCoverTrackedBody
{
	FBox CollisionBounds = FBox(ForceInit);
	int32 LastSeenScanIndex = INDEX_NONE;
};

/**
 * @brief Lets an environment scan sample only the areas around bodies that appeared, moved or disappeared since
 * the scan before; the worker keeps the cover found elsewhere. See FCoverChangedAreaScan.
 */
struct FCoverChangedAreaState
{
	TMap<FCoverObstacleKey, FCoverTrackedBody> TrackedBodies;

	// What the environment scan being run samples again.
	FCoverChangedAreaScan ActiveScan;

	// Changed cells of a scan that ran while the navigation mesh was being rebuilt, sampled once more by the
	// next scan: a broken wall's area may have been sampled before its navmesh caught up. Only a scan's own
	// changes are carried, once, so a navmesh that keeps rebuilding does not pile them up.
	TSet<FIntPoint> CarriedOverCells;
	TSet<FIntPoint> ActiveScanOwnChangedCells;
	bool bNavigationBuildAtScanStart = false;
	bool bLastScanRepublished = false;
	// Counts rescans that could have been partial, so -CoverChangedAreaVerify=N verifies every Nth of them.
	int32 MergeableScanCount = 0;

	// Settings the kept cover was found with; other settings need a full scan.
	FCoverFinderSettingsSnapshot KeptCellsSettings;

	int32 NextRefreshSlot = 0;

	// Fixed game-thread cost of the last environment scan, whatever share it sampled: gathering the bodies of the
	// whole map, and publishing the merged cover.
	double LastGatherMilliseconds = 0.0;
	double LastPublishMilliseconds = 0.0;

	// True once the worker holds the cover of a finished environment scan. Cleared while a scan runs, so a scan
	// that never finished makes the next one full.
	bool bWorkerKeepsCells = false;
	bool bFullRescanRequested = false;
};

/**
 * @brief What the scanner remembers about one thin obstacle between scans, so a forest is not probed from
 * scratch every few seconds: how wide its trunk is, and the cover its ring of probes found last time.
 * Everything is dropped when the obstacle moves.
 */
/** A prone point beside a crouch or standing point, after its location was checked against the world. */
struct FCoverProneCompanionCacheEntry
{
	FRTSCoverPoint Companion;
	int32 LastUsedPublicationIndex = 0;

	// False when there is no room to lie down beside the point; kept so it is not checked again.
	bool bHasLyingSpace = false;
};

struct FCoverThinObstacleCache
{
	FVector BoundsCenter = FVector::ZeroVector;

	// Bounds of the trunk at crouch height, for objects whose whole collision is too wide to be thin.
	FBox TrunkBounds = FBox(ForceInit);

	// Unpublished cover candidates from the last time the ring was probed.
	TArray<FRTSCoverPoint> RingCandidates;

	// Where the obstacle's ring is and how far its cover points reach; zero radius while it has no ring.
	FVector RingCenter = FVector::ZeroVector;
	float CoverRadius = 0.0f;

	// Soldiers that may hold a point around this obstacle at the same time.
	int32 SoldierCapacity = 1;

	// Stable number that ring probes carry instead of the key, and that spreads refreshes over the scans.
	uint32 CacheId = 0;
	int32 LastSeenScanIndex = INDEX_NONE;
	int32 LastRingProbeScanIndex = INDEX_NONE;
	bool bHasMeasuredTrunk = false;
	bool bFoundTrunk = false;
};

/** A wide object whose trunk still has to be measured; done inside the scan's per-frame budget. */
struct FCoverPendingTrunkMeasurement
{
	FCoverObstacleKey Key;
	FBox CollisionBounds = FBox(ForceInit);
};

/** Keeps incremental game-thread sampling data together so no array element address survives a mutation. */
struct FCoverFinderSamplingState
{
	TArray<FVector> SampleLocations;

	// Aimed probes, sampled after the grid: first the rings around thin obstacles, then the re-aimed hits that
	// the grid samples of this scan asked for.
	TArray<FCoverFocusedSample> FocusedSamples;
	TArray<FCoverPendingTrunkMeasurement> PendingTrunkMeasurements;
	int32 ReaimedSampleCount = 0;
	// The part of ReaimedSampleCount that was queued for a surface a grid position saw beyond its own reach.
	int32 FarSurfaceSampleCount = 0;
	int32 MeasuredTrunkCount = 0;
	int32 ReusedRingObstacleCount = 0;

	// Ring the aimed probe being sampled belongs to; zero for grid samples and re-aimed probes.
	uint32 CurrentObstacleCacheId = 0;
	bool bCurrentSampleMayFindOpenFrameCover = false;

	// Grid position the sample being sampled belongs to, handed on to the aimed probes it asks for.
	FVector CurrentOriginLocation = FVector::ZeroVector;
	bool bCurrentFromThinObstacleRing = false;

	// Coarse position and direction of every re-aimed probe already queued, so one tree trunk grazed from
	// several grid positions is not probed again for each of them.
	TSet<FIntVector> QueuedReaimKeys;

	TArray<FCoverProbeObservation> ObservationChunk;
	FCoverProbeObservation CurrentObservation;

	// Search direction of the aimed probe being sampled; zero while a grid sample is sampled.
	FVector CurrentFocusDirection = FVector::ZeroVector;

	// Horizontal distance from the aimed probe's position to the spot it looks at.
	float CurrentFocusDistance = 0.0f;
	int32 NextSampleIndex = 0;
	int32 CurrentDirectionIndex = 0;
	bool bHasCurrentObservation = false;

	void Reset();
	int32 GetSampleCount() const { return SampleLocations.Num() + FocusedSamples.Num(); }
	bool GetIsSamplingFocusedSample() const { return not CurrentFocusDirection.IsNearlyZero(); }
	bool GetHasWorkLeft() const
	{
		return NextSampleIndex < GetSampleCount() || bHasCurrentObservation || not PendingTrunkMeasurements.IsEmpty();
	}
};

/** Holds per-generation timing before it is converted into the public performance snapshot. *//** Holds per-generation timing before it is converted into the public performance snapshot. */
struct FCoverFinderPerformanceAccumulator
{
	double ScanStartSeconds = 0.0;
	double TotalGameThreadSeconds = 0.0;
	double MaximumGameThreadFrameSeconds = 0.0;
	int32 SamplingFrameCount = 0;
	int32 ProjectedSampleCount = 0;
	int32 WorldQueryCount = 0;
	int32 StandingSurfaceDirectionCount = 0;
	int32 StandingOpeningCount = 0;
	int32 ValidatedStandingGapCount = 0;

	void Reset(double StartSeconds);
};

/** A strip one player's soldiers never take cover in, like the exit of a building where that player's units appear. */
struct FRTSCoverKeepOutZone
{
	int32 ZoneId = 0;
	int32 OwningPlayer = 0;
	FVector2D Start = FVector2D::ZeroVector;
	// Flat and normalised.
	FVector2D Forward = FVector2D(1.f, 0.f);
	// How far the strip reaches back from Start (against Forward) and ahead of it.
	float BehindLength = 0.f;
	float AheadLength = 0.f;
	float HalfWidth = 0.f;
};

/**
 * @brief Scans Character navigation incrementally and publishes directional infantry cover found by a worker thread.
 * Callers query immutable snapshots; world collision and navigation never leave the game thread.
 */
UCLASS()
class RTS_SURVIVAL_API URTSCoverFinderWorldSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

#if WITH_DEV_AUTOMATION_TESTS && !UE_BUILD_SHIPPING
	friend struct FSquadAdvanceDiagnosticAccess;
#endif

public:
	/**
	 * @brief Keeps one player's soldiers from taking cover in a strip: an AI building's exit, where that player's
	 * trained units appear (UEnemyBuildingTrainerComponent). Only cover taken without a target (idle, automatic) is
	 * limited; combat and stress-retreat cover still use every point.
	 * @return The zone's id for UpdateCoverKeepOutZone and RemoveCoverKeepOutZone.
	 */
	int32 AddCoverKeepOutZone(const FRTSCoverKeepOutZone& Zone);
	/** Moves or resizes a zone (the building moved or changed owner); false when there is no zone with this id. */
	bool UpdateCoverKeepOutZone(const FRTSCoverKeepOutZone& Zone);
	void RemoveCoverKeepOutZone(const int32 ZoneId);
	/** Whether a point lies in a keep-out zone of this player. */
	bool GetIsInCoverKeepOutZone(const FVector& Location, const int32 OwningPlayer) const;

	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Tick(float DeltaTime) override;
	/** @brief Client: from the first squad move preview on, find the cover points that preview shows. */
	void NetCopy_WantCoverPoints() { bM_NetPreviewWantsCover = true; }
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }
	virtual bool IsTickableInEditor() const override { return false; }

	const TArray<FRTSCoverPoint>& GetCoverPointsView() const { return M_CoverPoints; }

	UFUNCTION(BlueprintPure, Category="Cover Finder")
	TArray<FRTSCoverPoint> GetCoverPoints() const { return M_CoverPoints; }

	/**
	 * @brief Copies nearby points for later squad scoring without exposing mutable subsystem storage.
	 * @param SearchLocation Center of the requested region.
	 * @param SearchRadius Maximum three-dimensional distance in centimeters.
	 * @return Cover points currently published inside the region.
	 */
	UFUNCTION(BlueprintPure, Category="Cover Finder")
	TArray<FRTSCoverPoint> FindCoverPointsInRadius(
		const FVector& SearchLocation,
		float SearchRadius) const;

	UFUNCTION(BlueprintPure, Category="Cover Finder")
	FRTSCoverFinderPerformance GetLastPerformanceSnapshot() const { return M_LastPerformanceSnapshot; }

	UFUNCTION(BlueprintPure, Category="Cover Finder")
	FRTSTacticalCoverPerformance GetTacticalPerformanceSnapshot() const { return M_TacticalPerformanceSnapshot; }

	/** @brief Starts a full scan as soon as the one running is done; everything is sampled again. */
	UFUNCTION(BlueprintCallable, Category="Cover Finder")
	void ForceRescan();

	/**
	 * @brief Starts the next scan as soon as the one running is done. Unlike ForceRescan it may sample only the
	 * areas that changed, which is enough when the change was an actor that came or went.
	 */
	void RequestRescanSoon();

	/**
	 * @brief Adds a static actor's authored points to the same spacing-controlled publication used by scanned cover.
	 * @param CoverPoints World-space points copied from the provider component at BeginPlay.
	 * @return Non-zero registration ID used to remove exactly this provider when its actor ends play.
	 */
	uint64 RegisterAuthoredCoverProvider(AActor* ProviderActor, TArray<FRTSCoverPoint>&& CoverPoints);

	uint64 RegisterAuthoredCoverProvider(TArray<FRTSCoverPoint>&& CoverPoints)
	{
		return RegisterAuthoredCoverProvider(nullptr, MoveTemp(CoverPoints));
	}

	/**
	 * @brief Removes one provider immediately and invalidates equivalent cached scan points until the next rescan.
	 * @param RegistrationId ID returned by RegisterAuthoredCoverProvider.
	 */
	void UnregisterAuthoredCoverProvider(uint64 RegistrationId);

	void RegisterSquadUnit(ASquadUnit* SquadUnit);
	void UnregisterSquadUnit(ASquadUnit* SquadUnit);

	/**
	 * @brief Reserves the best nearby point so squads can choose cover without sharing one physical slot.
	 * @param SquadUnit Unit requesting a point; ownership is also used for target-channel selection.
	 * @param TargetActor Optional target whose direction and firing lane constrain the result.
	 * @param TargetLocation Current aim location for the target-specific firing-lane trace.
	 * @param OutCoverPoint Reserved point when successful.
	 * @param MaximumDistanceToTarget Keeps the point inside weapon range of the target; zero disables the limit.
	 * @return True when a currently published and unclaimed point was reserved.
	 */
	bool TryReserveBestCoverPoint(
		ASquadUnit& SquadUnit,
		AActor* TargetActor,
		const FVector& TargetLocation,
		FRTSCoverPoint& OutCoverPoint,
		float MaximumDistanceToTarget = 0.0f);

	/**
	 * @brief Reserves the point that best shields a soldier from the enemies it is fighting.
	 * Used instead of the nearest point as soon as the soldier has a target, and again while it is in cover to
	 * find out whether the enemy has moved around that cover.
	 * @param SquadUnit Unit requesting a point.
	 * @param TargetActor The enemy the unit shoots at; it must be reachable by a firing lane from the point.
	 * @param Threats That target's location plus the other enemies the unit's squad is engaging.
	 * @param WeaponRange Range of the unit's weapon; keeps the point inside it and at the distance that weapon
	 * fights at, never far forward toward the target. Zero disables these distance limits.
	 * @param OccupiedCoverPoint The point the unit holds now, or nullptr; the result must be clearly better.
	 * @param OutCoverPoint Reserved point when successful.
	 * @return True when a point was reserved; false keeps the unit where it is.
	 */
	bool TryReserveCombatCoverPoint(
		ASquadUnit& SquadUnit,
		AActor& TargetActor,
		const FRTSCombatCoverThreats& Threats,
		float WeaponRange,
		const FRTSCoverPoint* OccupiedCoverPoint,
		FRTSCoverPoint& OutCoverPoint);

	/** @return The designer's combat cover values, copied for the scoring functions. */
	FRTSCombatCoverSettings BuildCombatCoverSettings() const;

	// How far this soldier may go for cover by itself: the enemy's infantry has its own, larger radius.
	float GetAutomaticCoverSearchRadius(const ASquadUnit& SquadUnit) const;

	/**
	 * @brief Reserves one specific point, for a soldier whose player-planned move ended on it.
	 * @param SquadUnit Unit that was sent to the point.
	 * @param PointId Point shown to the player in the move preview.
	 * @param OutCoverPoint Current published data of that point when successful.
	 * @return False when the point is gone, taken by another unit, or currently reported unreachable.
	 */
	bool TryReserveCoverPointById(ASquadUnit& SquadUnit, int64 PointId, FRTSCoverPoint& OutCoverPoint);

	/**
	 * @brief Reserves cover for a stressed soldier that lies further from what frightens him. He fires blind
	 * from there, so no firing lane is tested; the point only has to shield him from the threat.
	 * @param SquadUnit The stressed soldier.
	 * @param ThreatLocation Where his enemy is.
	 * @param MaximumDisplacement How far from where he is the new point may lie.
	 * @param MaximumDistanceToThreat Keeps him inside his weapon's range; zero or less for no limit.
	 * @param OutCoverPoint The reserved point when successful.
	 * @return False when no free point lies clearly further from the threat.
	 */
	bool TryReserveStressRetreatCoverPoint(
		ASquadUnit& SquadUnit,
		const FVector& ThreatLocation,
		float MaximumDisplacement,
		float MaximumDistanceToThreat,
		FRTSCoverPoint& OutCoverPoint);

	/** @return The behaviour class of stressed soldiers from the cover settings, loaded once per world. */
	TSubclassOf<UInfantryStressBehaviour> GetInfantryStressBehaviourClass();

	/**
	 * @brief Hands a soldier that just got stressed a behaviour object of the configured class. Objects that
	 * were given back are handed out again, so a long fight does not keep creating new ones.
	 * @return The behaviour, or null when the class could not be loaded.
	 */
	UInfantryStressBehaviour* AcquireInfantryStressBehaviour();

	// Takes back the behaviour of a soldier whose stress is over; EndOnSoldier must have been called on it.
	void ReleaseInfantryStressBehaviour(UInfantryStressBehaviour* Behaviour);

	// Stressed soldiers are ticked from here, all on one cadence, instead of each running a timer of its own.
	void RegisterStressedUnit(ASquadUnit& SquadUnit);
	void UnregisterStressedUnit(const ASquadUnit& SquadUnit);

	/**
	 * @brief Gives the montage that plays one spray animation on a slot. Every soldier of the world shares the
	 * one montage per animation; without this each clip a stressed soldier plays would be a new object.
	 * @param SprayAnimation The sequence to wrap.
	 * @param SlotName Slot of the AnimGraph it is played on.
	 * @param BlendSeconds Blend in and blend out time of the montage.
	 * @return The shared montage, or null when the sequence is not valid.
	 */
	UAnimMontage* FindOrAddSprayMontage(UAnimSequenceBase* SprayAnimation, FName SlotName, float BlendSeconds);

	/**
	 * @brief Counts the soldiers holding cover around one thin obstacle.
	 * @param ThinObstacleId Obstacle id carried by its cover points.
	 * @param IgnoredUnit A unit whose own reservation does not count, or nullptr.
	 * @param IgnoredUnits More units whose reservations do not count, or nullptr.
	 * @return Number of other soldiers with a reserved point around that obstacle.
	 */
	int32 GetThinObstacleReservationCount(
		uint32 ThinObstacleId,
		const ASquadUnit* IgnoredUnit,
		const TSet<const ASquadUnit*>* IgnoredUnits = nullptr) const;

	// Actors whose cover was read from their sockets at map start, for tests and reports.
	int32 GetSocketCoverActorCount() const { return M_SocketCoverActorCount; }

	// Number of thin obstacles that hold more soldiers than they have room for; zero when the limit works.
	int32 GetOverCapacityThinObstacleCount() const;

	/** @return Unit holding the reservation on a point, or nullptr when it is free. */
	const ASquadUnit* GetCoverReservationOwner(int64 PointId) const;

	void ReleaseCoverReservation(const ASquadUnit& SquadUnit, int64 PointId);

	// Called when a unit gave up walking to a point, so nobody else is sent to the same blocked slot for a while.
	void ReportCoverPointUnreachable(int64 PointId);
	bool GetIsCoverPointPublished(int64 PointId) const;

	/**
	 * @brief Reads the usable cover sockets of an actor that implements IRTSCoverSocketSource again and replaces
	 * what was published for it; sockets that disappeared are revoked so their occupants leave at once.
	 * @param CoverActor Actor whose set of usable sockets changed, or that was spawned after the map started.
	 */
	void RefreshCoverSocketsOfActor(AActor* CoverActor);

	/**
	 * @brief Publishes cover sockets of an actor spawned during play whose mesh has none for it, such as a hedgehog
	 * of a row (a geometry collection). The sockets work like mesh cover sockets; the class need not be listed.
	 * Read once more when the navigation mesh has taken in the actor's own nav areas. Registering an actor again
	 * replaces its points; they go when it is destroyed or UnregisterSocketCoverOfActor is called.
	 * @param CoverActor Actor the sockets belong to.
	 * @param CoverSockets Named world transforms; the name decides the kind of cover as on a mesh socket.
	 * @param bSnapSoldiersToSockets Whether soldiers hold these points on the socket instead of on the navmesh.
	 */
	void RegisterSocketCoverOfSpawnedActor(
		AActor* CoverActor,
		const TArray<FRTSSpawnedCoverSocket>& CoverSockets,
		bool bSnapSoldiersToSockets = false);

	/** @brief Takes an actor's socket cover away while it still stands, such as a hedgehog that was shot down. */
	void UnregisterSocketCoverOfActor(const AActor* CoverActor);

	/**
	 * @brief A part of an actor that still stands has fallen, such as one bay of a house: soldiers in cover right behind that
	 * part leave it now, and its points are not offered again until later scans have seen the gap. Without this call a soldier
	 * waits for the loss tolerance, because the actor itself still exists. Changes neither scans nor published points.
	 * @param Provider Actor whose part fell; points of other actors are left alone.
	 * @param FallenPart World box in which the part stood.
	 * @return Number of soldiers that lost their cover.
	 */
	int32 ForgetCoverAtFallenPart(const AActor& Provider, const FBox& FallenPart);

	// True for a short while after the point's socket was taken away by its actor, such as a wall that fell.
	bool GetWasCoverPointRevoked(int64 PointId) const;
	AActor* ResolveBlockingProvider(const FRTSCoverPoint& CoverPoint) const;

	/**
	 * @brief Lists the objects a soldier in this cover has directly in front of him.
	 * The scan remembers one object per point, but a crystal cluster or a wreck with loose parts is several
	 * actors, and a shot that clears the first still hits the next.
	 * @param CoverPoint Point the soldier occupies.
	 * @param OutObstacleActors Receives the point's own cover object and every other object in the same spot.
	 */
	void GatherCoverObstacleActors(const FRTSCoverPoint& CoverPoint, TArray<AActor*>& OutObstacleActors) const;

	/**
	 * @brief Validates a single target lane on the target team's collision trace channel.
	 * @param SquadUnit Unit occupying the point and choosing the enemy channel.
	 * @param CoverPoint Point whose posture determines the approximate muzzle origin.
	 * @param TargetActor Actor that must be the first blocking target-channel hit.
	 * @param TargetLocation Current world-space aim location.
	 * @return True only when this posture has a direct lane to this target.
	 */
	bool GetHasTargetSpecificFiringLane(
		const ASquadUnit& SquadUnit,
		const FRTSCoverPoint& CoverPoint,
		const AActor& TargetActor,
		const FVector& TargetLocation);

	/**
	 * @brief Decides whether an occupied point still serves the unit against its current target.
	 * @param SquadUnit Unit occupying the point and choosing the enemy channel.
	 * @param CoverPoint Point whose normal and posture are tested.
	 * @param TargetActor Actor that must be the first blocking target-channel hit.
	 * @param TargetLocation Current world-space aim location.
	 * @return True when the point faces the target and has a direct firing lane to it.
	 */
	bool GetIsCoverPointValidAgainstTarget(
		const ASquadUnit& SquadUnit,
		const FRTSCoverPoint& CoverPoint,
		const AActor& TargetActor,
		const FVector& TargetLocation);

	/**
	 * @return Default horizontal step from a standing point to its exposed firing position; zero for crouch cover.
	 * Units with an expose montage use that animation set's designer offset instead.
	 */
	FVector GetStandingPeekOffset(const FRTSCoverPoint& CoverPoint) const;

	// False until landscape and environment geometry have both been published at least once.
	bool GetHasCompletedFullScan() const { return bM_EnvironmentScanComplete; }

	void LogPerformanceReport() const;

	/**
	 * @brief Debug tool: logs and draws why the scanner does or does not publish cover at a location.
	 * Does nothing unless cover debug symbols are compiled in.
	 * @param GroundLocation Location to explain, normally the ground under the cursor.
	 */
	void ExplainCoverAtLocation(const FVector& GroundLocation);

	void RequestDebugCapture(const FString& ScreenshotName = FString());
	void RequestTestCoverValidation(float DelaySeconds, bool bCaptureScreenshot);

private:
	friend struct FRTSGarrison;
	TUniquePtr<FCoverFinderWorker> M_Worker;
	FCoverFinderSamplingState M_SamplingState;
	FCoverFinderPerformanceAccumulator M_PerformanceAccumulator;
	FCoverFinderSettingsSnapshot M_ActiveSettings;
	FRTSCoverFinderPerformance M_LastPerformanceSnapshot;
	FRTSTacticalCoverPerformance M_TacticalPerformanceSnapshot;
	TArray<FRTSCoverPoint> M_CoverPoints;
	TArray<FRTSCoverPoint> M_LandscapeCoverPoints;
	TArray<FRTSCoverPoint> M_EnvironmentCoverPoints;
	TMap<uint64, TArray<FRTSCoverPoint>> M_AuthoredCoverProviders;
	TMap<uint64, TWeakObjectPtr<AActor>> M_BlockingProviderActors;
	TMap<TWeakObjectPtr<AActor>, uint64> M_BlockingProviderHandles;
	TMap<int64, int32> M_CoverPointIndices;
	TMap<FIntPoint, TArray<int32>> M_CoverSpatialGrid;
	TMap<int64, TWeakObjectPtr<ASquadUnit>> M_CoverReservations;
	// Point ID to the world time at which a slot that could not be walked to may be offered again.
	TMap<int64, float> M_UnreachableCoverPointExpiry;
	TArray<TWeakObjectPtr<ASquadUnit>> M_RegisteredSquadUnits;
	TArray<FBox> M_CachedNavigationTileBounds;
	FBox M_LastScanBounds = FBox(ForceInit);
	uint64 M_ActiveGeneration = 0;
	uint64 M_NextProviderRegistrationId = 1;
	uint64 M_NextBlockingProviderHandle = 1;
	int32 M_NextTacticalUnitIndex = 0;
	float M_CachedAgentRadius = 0.0f;
	float M_CachedAgentHeight = 0.0f;
	float M_TimeUntilNextScan = 0.0f;
	// Grows while the scan keeps being postponed for missing navigation; zero once a scan starts.
	float M_PostponedScanRetrySeconds = 0.0f;
	ECoverFinderScanState M_ScanState = ECoverFinderScanState::Idle;
	ECoverFinderScanDomain M_ActiveScanDomain = ECoverFinderScanDomain::Landscape;
	bool bM_LandscapeScanComplete = false;
	bool bM_EnvironmentScanComplete = false;
	bool bM_ForceRescanAfterCurrent = false;
	bool bM_CaptureAfterScan = false;
	bool bM_RestoreCaptureLighting = false;
	bool bM_CaptureLightingWasEnabled = true;
	int32 M_CaptureFramesRemaining = 0;
	FString M_PendingScreenshotPath;

#if RTS_WITH_MAP_TESTS
	// Map test scenarios; not part of a shipping build. Started from the command line, ticked while they run.
	FCoverTestScenario M_TestCoverScenario;
	FCoverCombatTestScenario M_CombatCoverScenario;
	FCoverCountTestScenario M_CoverCountScenario;
	FCoverTrenchTestScenario M_TrenchCoverScenario;
	FCoverRuntimeTrenchTestScenario M_RuntimeTrenchScenario;
	FCoverStressTestScenario M_StressScenario;
	FCoverStressPerfScenario M_StressPerfScenario;
	FSquadPerfScenario M_SquadPerfScenario;
	FMedicHealTestScenario M_MedicHealScenario;
	FSquadMarchTestScenario M_SquadMarchScenario;
	FSquadRetreatDeathTestScenario M_SquadRetreatDeathScenario;
	FVehicleAvoidanceScenario M_VehicleAvoidanceScenario;
	FAlliedVehiclePassageScenario M_AlliedVehiclePassageScenario;
	FTrenchRampCrossingScenario M_TrenchRampCrossingScenario;
	FTraceImpactVfxPerfScenario M_TraceImpactVfxPerfScenario;
	FB4HowitzerTestScenario M_B4HowitzerScenario;
	FGunPitTestScenario M_GunPitScenario;
	FRedLineTourScenario M_RedLineTourScenario;
	void StartCommandLineMapTests();
	void TickMapTests(float DeltaTime);
#endif

	// Kept loaded here, so a soldier that gets stressed in the middle of a fight never waits for the class.
	UPROPERTY(Transient)
	TSubclassOf<UInfantryStressBehaviour> M_InfantryStressBehaviourClass;

	bool bM_HasLoadedInfantryStressBehaviourClass = false;

	// Behaviour objects of soldiers whose stress is over, waiting for the next soldier that gets stressed.
	UPROPERTY(Transient)
	TArray<TObjectPtr<UInfantryStressBehaviour>> M_FreeStressBehaviours;

	UPROPERTY(Transient)
	TMap<TObjectPtr<UAnimSequenceBase>, TObjectPtr<UAnimMontage>> M_SprayMontages;

	TArray<TWeakObjectPtr<ASquadUnit>> M_StressedUnits;
	float M_SecondsUntilStressTick = 0.0f;
	void TickStressedUnits(float DeltaTime);

	/**
	 * @brief Visits the published cover points around a location in place, without copying them.
	 * @param SearchLocation Centre of the search.
	 * @param SearchRadius Maximum three-dimensional distance in centimeters.
	 * @param Visitor Called for every point within the radius; the reference is only valid during the call.
	 */
	void ForEachCoverPointInRadius(
		const FVector& SearchLocation,
		float SearchRadius,
		TFunctionRef<void(const FRTSCoverPoint&)> Visitor) const;

	// Cover that actors carry on their sockets is registered once, on the first tick of the map.
	bool bM_HasRegisteredSocketCover = false;
	int32 M_SocketCoverActorCount = 0;

	// The actor behind each socket cover registration; when it is destroyed its points are taken out again.
	TMap<uint64, TWeakObjectPtr<AActor>> M_SocketCoverProviders;

	// Points whose socket was taken away while its actor lives on, with the time until which that is remembered.
	TMap<int64, float> M_RevokedCoverPointExpiry;

	/** @brief An actor whose sockets could not all be placed yet, and how often that was tried. */
	struct FActorSocketCoverRetry
	{
		float NextAttemptWorldSeconds = 0.0f;
		int32 AttemptCount = 0;
	};

	// Right after a map starts the navigation mesh around a building is still taking in the building's own
	// navigation areas, and approach locations there are not found yet.
	TMap<TWeakObjectPtr<AActor>, FActorSocketCoverRetry> M_ActorSocketCoverRetries;

	// Socket sources that asked to be read before the map start registration, such as a trench spawned in the
	// first frame; their class need not be listed in the cover settings.
	TArray<TWeakObjectPtr<AActor>> M_ActorSocketSourcesAwaitingRegistration;

	/** @brief A spawned actor whose cover sockets are read, and when. */
	struct FSpawnedSocketCoverRead
	{
		TWeakObjectPtr<AActor> CoverActor;
		TArray<FRTSSpawnedCoverSocket> CoverSockets;
		bool bSnapSoldiersToSockets = false;
		float ReadAtWorldSeconds = 0.0f;
		int32 RereadsLeft = 0;
	};

	// Spawned actors with cover sockets that asked before the map start registration; read at its end.
	TArray<FSpawnedSocketCoverRead> M_SpawnedSocketCoverAwaitingRegistration;

	// Spawned actors read again a few times while their own nav areas get into the navigation mesh: a point first
	// projected onto the ground under the new actor would otherwise stay inside the area that now keeps soldiers out.
	TArray<FSpawnedSocketCoverRead> M_SpawnedSocketCoverRereads;

	// Rings around the thin obstacles found while gathering the bounds of the next environment scan.
	TArray<FCoverFocusedSample> M_PendingThinObstacleSamples;

	TMap<FCoverObstacleKey, FCoverThinObstacleCache> M_ThinObstacleCaches;
	TMap<uint32, FCoverObstacleKey> M_ObstacleKeysByCacheId;
	uint32 M_NextObstacleCacheId = 1;
	int32 M_EnvironmentScanIndex = 0;
	FCoverChangedAreaState M_ChangedArea;

	// Gathered with the bounds of the next environment scan and handed over when that scan begins.
	TArray<FRTSCoverPoint> M_PendingReusedRingCandidates;
	TArray<FCoverPendingTrunkMeasurement> M_PendingTrunkMeasurements;
	int32 M_PendingReusedRingObstacleCount = 0;

	// Prone points placed beside crouch and standing points, by the ID of the point they belong to. Checking
	// one against the world costs queries, so each is checked once and kept for as long as its point exists.
	TMap<int64, FCoverProneCompanionCacheEntry> M_ProneCompanionCache;
	int32 M_PublicationIndex = 0;

	// Prone points of the previous publication that the latest one no longer has; reported with the scan timings.
	int32 M_PronePointsLostAtLastPublication = 0;

	// RTS.CoverFinder.ExplainAtCursor; only registered when cover debug symbols are compiled in.
	IConsoleObject* M_ExplainConsoleCommand = nullptr;

	// -CoverFinderExplainAt="X Y Z" explains one location as soon as the first scan is published.
	bool bM_HasRunCommandLineExplain = false;

	const URTSCoverFinderDeveloperSettings* GetCoverFinderSettings() const;
	const ANavigationData* GetCharacterNavigationData() const;

	/**
	 * @brief Copies valid Character-nav tile bounds and agent dimensions before worker planning begins.
	 * @param OutTileBounds Populated Recast tile bounds for this world.
	 * @param OutAgentRadius Character navigation radius used by side-clearance checks.
	 * @param OutAgentHeight Character navigation height used by capsule checks.
	 * @return True when usable Character Recast navigation data was found.
	 */
	bool GatherNavigationScanInputs(
		TArray<FBox>& OutTileBounds,
		float& OutAgentRadius,
		float& OutAgentHeight);

	/**
	 * @brief Bounds recurring scans to non-landscape collision components so static terrain is not reprocessed.
	 * @param OutEnvironmentBounds Expanded component bounds used by the worker to build its navigation sample grid.
	 * @return True when at least one non-landscape physical cover provider overlaps the navigable world bounds.
	 */
	bool GatherEnvironmentScanBounds(TArray<FBox>& OutEnvironmentBounds);

	/**
	 * @brief Adds the scan area of one very large object as the navigation tiles it overlaps, not as its box.
	 * A backdrop mesh kilometres wide would otherwise fill the whole scan with samples nobody can stand on and
	 * push real objects past the sample limit.
	 * @param ExpandedObjectBounds The object's collision bounds, widened by the cover search distance.
	 * @param OutEnvironmentBounds Receives one box per overlapped navigation tile.
	 */
	void AppendLargeObjectScanBounds(const FBox& ExpandedObjectBounds, TArray<FBox>& OutEnvironmentBounds) const;

	/**
	 * @brief Compares one scanned body with the last environment scan and records the area its change affects.
	 * @param BodyKey Component and instance of the body.
	 * @param CollisionBounds Its collision bounds now.
	 * @param InOutChangedAreas Receives the old and new area of a body that appeared or moved.
	 */
	void TrackBodyChange(const FCoverObstacleKey& BodyKey, const FBox& CollisionBounds, TArray<FBox>& InOutChangedAreas);

	/** @brief Forgets bodies this scan did not see and records the areas they left. */
	void RemoveVanishedBodies(TArray<FBox>& InOutChangedAreas);

	/**
	 * @brief Decides whether this environment scan samples only the changed areas and which cells those are.
	 * @param ChangedAreas Areas around bodies that appeared, moved or disappeared since the scan before.
	 */
	void PrepareChangedAreaScan(const TArray<FBox>& ChangedAreas);

	/**
	 * @return How far from a body a grid position can be whose cover depends on it: the grid position slides
	 * onto the navmesh, looks along the grid axes, and the aimed probe it asks for tests a standing gap beside it.
	 */
	float GetChangedAreaInfluenceDistance() const;

	/** @return True when the kept cover may be merged: there is some, and it was found with today's settings. */
	bool GetMayRescanOnlyChangedAreas() const;

	/** @return True when this scan probes the ring of a thin obstacle again instead of reusing its cover. */
	bool GetIsRingProbeDue(const FCoverThinObstacleCache& ObstacleCache, const FBox& RingBounds) const;

	/** @brief Logs what share of a full scan this scan samples, and what the fixed per-scan steps cost. */
	void LogChangedAreaPlan(const FCoverSamplePlanResult& PlanResult) const;

	/** In verify mode, logs where a partial merge differed and which cells changed, to find why offline. */
	void LogChangedAreaVerifyDetails(const FCoverGenerationResult& GenerationResult) const;

	/** @brief After an environment scan: the worker now keeps its cover; carries changes over a navmesh rebuild. */
	void AcceptChangedAreaScan(const FCoverGenerationResult& GenerationResult);

	/** @return True when the environment points of a scan are exactly those published already. */
	bool GetAreEnvironmentPointsUnchanged(const TArray<FRTSCoverPoint>& NewEnvironmentPoints) const;

	/**
	 * @brief Registers the cover of every actor of the configured socket cover classes from the sockets of its
	 * first mesh that has sockets. Used for trenches, which traces cannot find, and for hand-placed cover such as sandbag walls.
	 */
	void RegisterSocketCoverOnce();
	/** @brief Finds cover points in the world; gives nobody an order. */
	void TickCoverSearch(float DeltaTime);
	bool bM_NetPreviewWantsCover = false;

	/**
	 * @brief Builds one actor's cover points from the sockets of its first mesh that has sockets.
	 * @param CoverActor Actor of one of the configured socket cover classes.
	 * @param NameParts Part of a socket name that marks each kind of cover.
	 * @param bSnapSoldiersToSockets Whether soldiers hold these points on the socket instead of on the navmesh.
	 * @return One point per matching socket, facing along the socket's forward axis.
	 */
	TArray<FRTSCoverPoint> BuildSocketCoverPoints(
		const AActor& CoverActor,
		const FCoverSocketNameParts& NameParts,
		bool bSnapSoldiersToSockets) const;

	/**
	 * @brief Turns named socket transforms into cover points: the name decides the kind, the point is moved onto
	 * the navmesh close by, and a socket with only navmesh far below it is skipped.
	 * @param CoverActor Actor the sockets belong to; for the log.
	 * @param CoverSockets The sockets, in world space.
	 * @param NameParts Part of a socket name that marks each kind of cover.
	 * @param bSnapSoldiersToSockets Whether soldiers hold these points on the socket instead of on the navmesh.
	 * @param NavigationFilter Filter for moving points onto the navmesh; empty takes any navmesh, as the map start
	 * does. Spawned actors pass the infantry filter so no point lands in an area soldiers may not enter.
	 * @return One point per socket with a cover name, facing along the socket's forward axis.
	 */
	TArray<FRTSCoverPoint> BuildCoverPointsFromSockets(
		const AActor& CoverActor,
		const TArray<FRTSSpawnedCoverSocket>& CoverSockets,
		const FCoverSocketNameParts& NameParts,
		bool bSnapSoldiersToSockets,
		const TSharedPtr<const struct FNavigationQueryFilter, ESPMode::ThreadSafe>& NavigationFilter) const;

	/**
	 * @brief A spawned actor's nav area can cover the spot its socket was laid out on; the soldier then holds at
	 * the area's edge on the socket's side instead of being projected round to wherever navmesh is nearest.
	 * @param CoverSocket The socket, with how far it may step back.
	 * @param NavigationFilter Areas the soldier may stand in.
	 * @param OutNavigationLocation The first navmesh point stepping back from the socket.
	 * @return Whether such a point was found within the socket's step back.
	 */
	/** @return Whether the registration already publishes these points, so reading them again changes nothing. */
	bool GetAreSocketPointsUnchanged(uint64 PreviousRegistrationId, const TArray<FRTSCoverPoint>& SocketPoints) const;

	bool TryStepCoverSocketBackToNavigation(
		const FRTSSpawnedCoverSocket& CoverSocket,
		const TSharedPtr<const struct FNavigationQueryFilter, ESPMode::ThreadSafe>& NavigationFilter,
		FNavLocation& OutNavigationLocation) const;

	// Takes out the socket cover of actors that no longer exist, such as a sandbag wall that was destroyed.
	void RemoveSocketCoverOfDestroyedActors();

	/** @return The socket cover registration of the actor; zero when it has none. */
	uint64 FindSocketCoverRegistration(const AActor* CoverActor) const;

	/**
	 * @brief Builds and publishes the cover of one spawned actor's sockets, in place of what it had.
	 * @param CoverActor Actor the sockets belong to; its points go when it is destroyed.
	 * @param CoverSockets The actor's cover sockets in world space.
	 * @param bSnapSoldiersToSockets Whether soldiers hold these points on the socket instead of on the navmesh.
	 */
	void ReadSocketCoverOfSpawnedActor(
		AActor& CoverActor,
		const TArray<FRTSSpawnedCoverSocket>& CoverSockets,
		bool bSnapSoldiersToSockets);

	// Reads the spawned socket cover actors again whose navigation has had time to settle.
	void RereadSpawnedSocketCover();

	// Registers the actors of the configured classes that list their own cover sockets; part of the map start.
	void RegisterActorSocketCover(TSet<const AActor*>& InOutRegisteredActors);
	// Navigation of the agent without reporting an error when the world has none.
	const ANavigationData* FindNavigationDataForAgent(const FNavDataConfig& AgentConfig) const;
	void PostponeScanWithBackoff();
	// In the editor a configured class whose asset does not exist is a settings mistake; a packaged build only
	// leaves out classes no cooked map uses, so it stays silent there.
	static void ReportActorSocketCoverClassMissingInEditor(const TSoftClassPtr<AActor>& SoftActorClass);

	/**
	 * @brief Builds the cover points of an actor that lists its own sockets.
	 * @param CoverActor The actor, for the log.
	 * @param CoverSockets Its usable sockets.
	 * @return One point per socket with a cover name whose approach location lies on the navigation mesh.
	 */
	TArray<FRTSCoverPoint> BuildActorSocketCoverPoints(
		const AActor& CoverActor,
		const TArray<struct FRTSActorCoverSocket>& CoverSockets,
		int32& OutOffNavigationCount) const;

	// Reads the actors again whose sockets were not all reachable yet when they were last read.
	void RetryActorSocketCover();

	/**
	 * @brief Finds where a soldier leaves the navigation mesh to take a socket: the spot in front of it, or a
	 * little further out, that infantry can actually walk to from the street beyond.
	 * @param CoverSocket The socket; its approach location is the first spot tried.
	 * @param NavigationData Infantry navigation data.
	 * @param InfantryFilter Query filter of infantry, or null to accept any navigation mesh.
	 * @param OutApproachLocation The accepted spot on the navigation mesh.
	 * @return False when no spot in front of the socket can be walked to.
	 */
	bool TryFindWalkableApproach(
		const struct FRTSActorCoverSocket& CoverSocket,
		const ANavigationData& NavigationData,
		const TSharedPtr<const struct FNavigationQueryFilter, ESPMode::ThreadSafe>& InfantryFilter,
		FVector& OutApproachLocation) const;

	// Ids of the published points that belong to one registration.
	TSet<int64> CollectPublishedPointIds(uint64 RegistrationId) const;

	// Landscape is scanned once on its own, and soldiers stand on cover points without being cover themselves.
	static bool GetIsScannableEnvironmentComponent(const UPrimitiveComponent* PrimitiveComponent);

	/**
	 * @return World bounds of the collision that was overlapped. A tree's visual bounds include its crown and an
	 * instanced mesh's bounds include every instance, so neither says how wide one trunk is.
	 */
	static FBox GetOverlapCollisionBounds(const FOverlapResult& Overlap);

	/**
	 * @brief Decides what one overlapped object needs this scan: nothing, a trunk measurement, a fresh ring of
	 * probes, or only the cover its ring found earlier.
	 * @param Overlap The overlapped component or instance.
	 * @param CollisionBounds World bounds of its collision.
	 */
	void PlanThinObstacleProbing(const FOverlapResult& Overlap, const FBox& CollisionBounds);

	/**
	 * @brief Finds an obstacle's cache entry, creating it or clearing it when the obstacle has moved.
	 * @param Key Component and instance of the obstacle.
	 * @param CollisionBounds Its current collision bounds.
	 * @return The entry; only valid until the cache map is next added to.
	 */
	FCoverThinObstacleCache& FindOrAddThinObstacleCache(const FCoverObstacleKey& Key, const FBox& CollisionBounds);

	/**
	 * @brief Queues a ring of probes whose results replace what the cache holds for this obstacle.
	 * @param InOutCache The obstacle's cache entry.
	 * @param RingBounds Collision or trunk bounds the ring goes around.
	 * @param OutSamples Receives the ring.
	 */
	void ScheduleRingProbe(
		FCoverThinObstacleCache& InOutCache,
		const FBox& RingBounds,
		TArray<FCoverFocusedSample>& OutSamples) const;

	// Measures one waiting trunk inside the sampling budget and queues its ring when it turns out thin.
	void ProcessNextTrunkMeasurement(int32& InOutFrameWorldQueries);

	// Keeps what a ring probe found, so the following scans can publish it without probing again.
	void StoreRingCandidates(const FCoverProbeObservation& Observation);
	void RemoveUnseenThinObstacleCaches();

	// Marks every published point around a thin obstacle with that obstacle's id and capacity, whichever probe
	// found it, so the capacity also covers points the grid happened to find on the same pole.
	void TagThinObstacleCoverPoints();

	/**
	 * @brief Finds the bounds of an object's trunk at crouch height when its whole collision is too wide to tell.
	 * @param PrimitiveComponent Component to measure; its pivot is taken as the foot of the trunk.
	 * @param CollisionBounds World bounds of its collision.
	 * @param OutTrunkBounds Box around what the rays hit, from the ground to the top of the collision.
	 * @return False when nothing solid surrounds the pivot at crouch height.
	 */
	bool TryMeasureTrunk(
		const UPrimitiveComponent& PrimitiveComponent,
		const FBox& CollisionBounds,
		FBox& OutTrunkBounds) const;

		FCoverFinderSettingsSnapshot BuildSettingsSnapshot(float AgentRadius, float AgentHeight) const;
	FCoverFinderSettingsSnapshot BuildPublicationSettings() const;
	void BeginScan();
	bool PrepareScanInputs(TArray<FBox>& OutScanBounds);
	void PollWorkerResults();
	void AcceptSamplePlan(struct FCoverSamplePlanResult&& PlanResult);
	void AcceptGenerationResult(struct FCoverGenerationResult&& GenerationResult);
	void ProcessWorldSampling();
	bool StartNextObservation(
		const UNavigationSystemV1& NavigationSystem,
		const ANavigationData& NavigationData,
		int32& InOutFrameWorldQueries);
	void SampleCurrentDirection(
		const UNavigationSystemV1& NavigationSystem,
		const ANavigationData& NavigationData,
		int32& InOutFrameWorldQueries);

	/**
	 * @brief Looks up the next sample to probe, whether it is a grid position or an aimed probe.
	 * @param OutSample Planned position, not yet projected onto the navmesh; a grid position only fills Location.
	 * @return True when the sample is an aimed probe.
	 */
	bool GetNextPlannedSample(FCoverFocusedSample& OutSample) const;

	// Grid samples look in the eight fixed directions; an aimed probe only in its own.
	int32 GetCurrentSampleDirectionCount() const;
	FVector GetCurrentSampleDirection() const;

	// How far the knee probe of the current direction looks: further than the search distance for a grid
	// position looking along a grid axis at objects, where the next row of positions is a whole grid step away.
	float GetCurrentKneeProbeReach() const;

	/**
	 * @brief Looks for crouch cover behind an open frame of beams, which the regular height probes cannot see.
	 * @param NavigationSystem Current world navigation system.
	 * @param NavigationData Character nav data selected by the registry.
	 * @param ProbeLocation Navigable position on the obstacle's ring.
	 * @param DistanceToObstacleCentre Horizontal distance from that position to the middle of the obstacle.
	 * @param InOutDirectionObservation Receives the cover location when enough of the frame is in the way.
	 * @param InOutFrameWorldQueries Running query count used to enforce the hard frame cap.
	 */
	void SampleOpenFrameCover(
		const UNavigationSystemV1& NavigationSystem,
		const ANavigationData& NavigationData,
		const FVector& ProbeLocation,
		float DistanceToObstacleCentre,
		FCoverDirectionalObservation& InOutDirectionObservation,
		int32& InOutFrameWorldQueries);

	/**
	 * @brief Probes crouch and standing height where the lower probe hit, and the sides of a standing surface.
	 * @param ProtectedLocation Navigable position the probes start from.
	 * @param InOutDirectionObservation Holds the lower trace; receives the other traces and side openings.
	 * @param InOutFrameWorldQueries Running query count used to enforce the hard frame cap.
	 * @return True when lower and crouch probe hit the same surface, so regular cover rules apply.
	 */
	bool SampleRegularCoverHeights(
		const UNavigationSystemV1& NavigationSystem,
		const ANavigationData& NavigationData,
		const FVector& ProtectedLocation,
		FCoverDirectionalObservation& InOutDirectionObservation,
		int32& InOutFrameWorldQueries);

	/**
	 * @brief Checks whether a soldier can lie behind what the lower probe hit: low enough to fire over, and with
	 * navigable room to lie down at the designer's stand-off from it.
	 * @param ProbeLocation Navigable position the lower probe started from.
	 * @param InOutDirectionObservation Holds the lower and crouch traces; receives the prone evidence.
	 * @param InOutFrameWorldQueries Running query count used to enforce the hard frame cap.
	 */
	void SampleProneCover(
		const UNavigationSystemV1& NavigationSystem,
		const ANavigationData& NavigationData,
		const FVector& ProbeLocation,
		FCoverDirectionalObservation& InOutDirectionObservation,
		int32& InOutFrameWorldQueries);

	/**
	 * @brief Tests the room a lying soldier's body takes up, which is long and low instead of a standing column.
	 * @param GroundLocation Navigable position of the middle of the soldier.
	 * @param FacingDirection Horizontal direction the soldier's head points in.
	 * @return True when no object other than the ground and other soldiers is in that room.
	 */
	bool GetCanInfantryLieAt(const FVector& GroundLocation, const FVector& FacingDirection) const;

	/**
	 * @brief Adds the prone points that belong beside some of the published crouch and standing points.
	 * @param PublishedPronePointIds Prone points of the previous publication, which keep their place.
	 */
	void AppendProneCompanionPoints(const TSet<int64>& PublishedPronePointIds);

	/**
	 * @brief Moves a proposed prone companion onto the navmesh and checks there is room to lie there.
	 * @param InOutCompanion Proposed point; its location is replaced by the navigable one.
	 * @return False when the spot is off the navmesh or blocked.
	 */
	bool TryPlaceProneCompanion(FRTSCoverPoint& InOutCompanion) const;

	/**
	 * @brief Queues one straight-on probe for a surface that a grid probe only grazed.
	 * @param SampleLocation Navigable position the grazing probe was fired from.
	 * @param DirectionObservation The grazing probe's direction and what it hit.
	 */
	void QueueReaimedSample(const FVector& SampleLocation, const FCoverDirectionalObservation& DirectionObservation);

	/**
	 * @brief Queues one probe right in front of a surface that a grid position saw beyond its search distance.
	 * A wall along a grid line is out of reach of the rows beside it; this probe is what finds its cover.
	 * @param SampleLocation Navigable position the far-looking knee probe was fired from.
	 * @param DirectionObservation That probe's direction and, in LowerTrace, what it hit.
	 */
	void QueueFarSurfaceSample(const FVector& SampleLocation, const FCoverDirectionalObservation& DirectionObservation);

	// Adds an aimed probe unless one from about the same place in the same direction is already queued.
	// Returns true when it was added.
	bool QueueAimedSampleOnce(const FCoverFocusedSample& ReaimedSample);

	/**
	 * @brief Evaluates endpoint clearance only after all three height probes identify a continuous high surface.
	 * @param NavigationSystem Current world navigation system.
	 * @param NavigationData Character nav data selected by the registry.
	 * @param ProtectedLocation Navigable position behind the high cover.
	 * @param DirectionObservation Height evidence and resulting left/right endpoint data.
	 * @param InOutFrameWorldQueries Running query count used to enforce the hard frame cap.
	 */
	void SampleStandingSides(
		const UNavigationSystemV1& NavigationSystem,
		const ANavigationData& NavigationData,
		const FVector& ProtectedLocation,
		FCoverDirectionalObservation& DirectionObservation,
		int32& InOutFrameWorldQueries);
	void CompleteCurrentObservation();
	void FlushObservationChunk();
	void FinishWorldSampling();

	/**
	 * @brief Samples whether a full standing capsule can occupy the requested peek side and see past the cover.
	 * @param NavigationSystem Current world navigation system.
	 * @param NavigationData Character nav data selected by the registry.
	 * @param ProtectedLocation Navigable position behind the high cover.
	 * @param SearchDirection Direction from the infantry position toward the cover surface.
	 * @param SideDirection Left or right movement direction relative to the cover-facing orientation.
	 * @param InOutFrameWorldQueries Running query count used to enforce the hard frame cap.
	 * @param OutCoverLocation Last protected nav position immediately before the verified opening.
	 * @return True when the configured standing gap contains a navigable, collision-free firing position.
	 */
	bool SampleStandingGap(
		const UNavigationSystemV1& NavigationSystem,
		const ANavigationData& NavigationData,
		const FVector& ProtectedLocation,
		const FVector& SearchDirection,
		const FVector& SideDirection,
		int32& InOutFrameWorldQueries,
		FVector& OutCoverLocation);

	/**
	 * @brief Finds the transition from protecting high cover to open lateral space without assuming an actor class.
	 * @param ProtectedLocation Navigable position currently protected by the surface.
	 * @param SearchDirection Direction from the infantry position toward the surface.
	 * @param SideDirection Lateral direction in which the unit would step.
	 * @param InOutFrameWorldQueries Running query count used to enforce the hard frame cap.
	 * @param OutLastCoveredOffset Last sampled lateral offset still protected by high cover.
	 * @param OutFirstOpenOffset First sampled lateral offset beyond the high-cover edge.
	 * @return True when an edge is found within the bounded endpoint search distance.
	 */
	bool FindStandingOpening(
		const FVector& ProtectedLocation,
		const FVector& SearchDirection,
		const FVector& SideDirection,
		int32& InOutFrameWorldQueries,
		float& OutLastCoveredOffset,
		float& OutFirstOpenOffset);

	/**
	 * @brief Narrows the coarse opening search down to the wall edge so standing points sit a known distance from it.
	 * @param ProtectedLocation Navigable position currently protected by the surface.
	 * @param SearchDirection Direction from the infantry position toward the surface.
	 * @param SideDirection Lateral direction in which the unit would step.
	 * @param LastCoveredOffset Sampled lateral offset still protected by high cover.
	 * @param FirstOpenOffset Sampled lateral offset beyond the high-cover edge.
	 * @param InOutFrameWorldQueries Running query count used to enforce the hard frame cap.
	 * @return Largest lateral offset found that is still covered, within a few centimeters of the edge.
	 */
	float RefineStandingEdgeOffset(
		const FVector& ProtectedLocation,
		const FVector& SearchDirection,
		const FVector& SideDirection,
		float LastCoveredOffset,
		float FirstOpenOffset,
		int32& InOutFrameWorldQueries);

	/**
	 * @brief Rejects narrow seams by sweeping standing-capsule positions across the configured physical opening.
	 * @param NavigationSystem Current world navigation system.
	 * @param NavigationData Character nav data selected by the registry.
	 * @param ProtectedLocation Navigable position currently protected by the surface.
	 * @param SearchDirection Direction from the infantry position toward the surface.
	 * @param SideDirection Lateral direction in which the unit would step.
	 * @param FirstOpenOffset First sampled offset beyond the high-cover edge.
	 * @param InOutFrameWorldQueries Running query count used to enforce the hard frame cap.
	 * @return True when a standing capsule can traverse the full required opening.
	 */
	bool GetIsStandingGapIntervalOpen(
		const UNavigationSystemV1& NavigationSystem,
		const ANavigationData& NavigationData,
		const FVector& ProtectedLocation,
		const FVector& SearchDirection,
		const FVector& SideDirection,
		float FirstOpenOffset,
		int32& InOutFrameWorldQueries);

	/**
	 * @brief Samples the complete physical opening so tiny collision seams cannot masquerade as firing gaps.
	 * @param ProtectedLocation Navigable position currently protected by the surface.
	 * @param SearchDirection Direction from the infantry position toward the surface.
	 * @param SideDirection Lateral direction in which the unit would step.
	 * @param FirstOpenOffset First sampled offset beyond the high-cover edge.
	 * @param InOutFrameWorldQueries Running query count used to enforce the hard frame cap.
	 * @return True when no crouch-height obstruction exists anywhere across the required opening width.
	 */
	bool GetIsStandingGapTraceIntervalClear(
		const FVector& ProtectedLocation,
		const FVector& SearchDirection,
		const FVector& SideDirection,
		float FirstOpenOffset,
		int32& InOutFrameWorldQueries);

	/**
	 * @brief Confirms one candidate firing position is navigable, capsule-clear, and has an open firing lane.
	 * @param NavigationSystem Current world navigation system.
	 * @param NavigationData Character nav data selected by the registry.
	 * @param RequestedLocation World position requested for the standing capsule center path.
	 * @param SearchDirection Direction from the infantry position toward the surface.
	 * @param InOutFrameWorldQueries Running query count used to enforce the hard frame cap.
	 * @return True when the unit can occupy the position and see past the cover.
	 */
	bool GetIsStandingGapPositionOpen(
		const UNavigationSystemV1& NavigationSystem,
		const ANavigationData& NavigationData,
		const FVector& RequestedLocation,
		const FVector& SearchDirection,
		int32& InOutFrameWorldQueries);

	/**
	 * @brief Rejects nav projections inside non-nav-affecting walls, props, buildings, or vehicles.
	 * @param GroundLocation Projected floor position beneath the standing capsule.
	 * @param InOutFrameWorldQueries Running query count used to enforce the hard frame cap.
	 * @return True when the infantry capsule does not overlap any physical cover-provider geometry.
	 */
	bool GetCanInfantryOccupyLocation(
		const FVector& GroundLocation,
		int32& InOutFrameWorldQueries);

	/**
	 * @brief Builds the column a soldier's body needs at a position, as configured by the designer.
	 * @param GroundLocation Floor position the soldier would stand on.
	 * @param OutShapeCenter World location to test the shape at.
	 * @return The capsule that must be free of obstacles.
	 */
	FCollisionShape BuildStandingSpaceShape(const FVector& GroundLocation, FVector& OutShapeCenter) const;

	/**
	 * @brief Routes height probes to the cached landscape domain, recurring environment domain, or combined gap check.
	 * @param GroundLocation Projected infantry floor position.
	 * @param SearchDirection Horizontal direction toward potential cover.
	 * @param Height Probe height above the floor in centimeters.
	 * @param InOutFrameWorldQueries Running query count used to enforce the hard frame cap.
	 * @param TraceDomain Chooses current scan geometry or every physical cover provider.
	 * @return Plain trace evidence safe to copy to the worker thread.
	 */
	FCoverTraceObservation TraceCoverHeight(
		const FVector& GroundLocation,
		const FVector& SearchDirection,
		float Height,
		int32& InOutFrameWorldQueries,
		ECoverFinderTraceDomain TraceDomain = ECoverFinderTraceDomain::ActiveScan);

	/**
	 * @brief TraceCoverHeight with its own reach, for the one probe that may look past the search distance.
	 * @param GroundLocation Navigable floor position to probe from.
	 * @param SearchDirection Horizontal direction toward potential cover.
	 * @param Height Probe height above the floor in centimeters.
	 * @param ReachDistance Length of the probe in centimeters.
	 * @param InOutFrameWorldQueries Running query count used to enforce the hard frame cap.
	 * @param TraceDomain Chooses current scan geometry or every physical cover provider.
	 * @return Plain trace evidence safe to copy to the worker thread.
	 */
	FCoverTraceObservation TraceCoverReach(
		const FVector& GroundLocation,
		const FVector& SearchDirection,
		float Height,
		float ReachDistance,
		int32& InOutFrameWorldQueries,
		ECoverFinderTraceDomain TraceDomain);
	uint64 FindOrAddBlockingProviderHandle(AActor* ProviderActor);
	void RebuildCoverSpatialGrid();
	void TickTacticalCoverUnits();
	void RemoveInvalidTacticalReferences();

	/**
	 * @brief Limits expensive firing-lane traces to nearby points that already satisfy cheap tactical checks.
	 * @param SquadUnit Unit whose location and reservation ownership are evaluated.
	 * @param TargetActor Optional target; when valid the point must face away from it.
	 * @param TargetLocation Current target position used by the directional protection test.
	 * @param SearchRadius Maximum distance from the unit in centimeters.
	 * @param MaximumDistanceToTarget Weapon-range limit between point and target; zero disables the limit.
	 * @return Nearest candidates, capped to the small number that may receive line traces.
	 */
	TArray<FRTSCoverPoint> GatherBestTacticalCoverCandidates(
		const ASquadUnit& SquadUnit,
		const AActor* TargetActor,
		const FVector& TargetLocation,
		float SearchRadius,
		float MaximumDistanceToTarget);

	FIntPoint GetCoverSpatialCell(const FVector& Location) const;
	FVector BuildFiringLaneStart(const ASquadUnit& SquadUnit, const FRTSCoverPoint& CoverPoint) const;
	bool GetIsCandidateProtectedFromTarget(
		const FRTSCoverPoint& CoverPoint,
		const FVector& TargetLocation) const;

	// Free, reachable, not just given up by this unit, and its cover object still exists.
	bool GetIsCoverPointAvailableToUnit(const FRTSCoverPoint& CoverPoint, const ASquadUnit& SquadUnit) const;

	TArray<FRTSCoverKeepOutZone> M_CoverKeepOutZones;
	int32 M_NextCoverKeepOutZoneId = 1;

	/**
	 * @brief The cheap checks a point must pass before it is scored as combat cover for this unit.
	 * @param CoverPoint Candidate point.
	 * @param SquadUnit Unit requesting a point.
	 * @param OccupiedCoverPoint The point the unit holds now, or nullptr; it is never its own candidate.
	 * @param TargetLocation Where the unit's target is.
	 * @param DistanceLimits The engagement distances of the unit's weapon.
	 * @return True when the point may be scored.
	 */
	bool GetIsCombatCoverCandidate(
		const FRTSCoverPoint& CoverPoint,
		const ASquadUnit& SquadUnit,
		const FRTSCoverPoint* OccupiedCoverPoint,
		const FVector& TargetLocation,
		const FRTSCombatCoverDistanceLimits& DistanceLimits) const;
	bool GetIsPointReservedByAnotherUnit(int64 PointId, const ASquadUnit& SquadUnit) const;
	bool GetIsCoverPointTemporarilyUnreachable(int64 PointId) const;
	void RebuildPublishedCoverPoints();
	void RemoveGeneratedDuplicates(const TArray<FRTSCoverPoint>& RemovedProviderPoints);
	void RecordSamplingFrame(double FrameStartSeconds);
	void PublishPerformanceSnapshot(const struct FCoverGenerationResult& GenerationResult);
	void DrawPublishedCover() const;
	void PrepareDebugCapture();
	void TickDebugCapture();
	void RestoreCaptureLighting();

	// Everything below is the "explain at cursor" debug tool; each of these returns at once unless cover debug
	// symbols are compiled in.
	void TickCommandLineExplain();
	void RegisterExplainConsoleCommand();
	void UnregisterExplainConsoleCommand();
	static void RunExplainConsoleCommand(const TArray<FString>& Arguments, UWorld* World);
	void Explain_LogPublishedCoverNear(const FVector& GroundLocation) const;

	/** @return Names of the objects a soldier's capsule standing on GroundLocation overlaps, and how. */
	FString Explain_DescribeCapsuleOverlaps(const FVector& GroundLocation) const;

	/** @return The heights above the ground, in slices, at which an object intrudes on a soldier's position. */
	FString Explain_DescribeBlockedHeights(const FVector& GroundLocation) const;

	/**
	 * @brief Builds the ring a scan would probe around an obstacle, measuring its trunk on the spot.
	 * @param Overlap The overlapped component or instance.
	 * @param CollisionBounds World bounds of its collision.
	 * @param OutSamples Receives the ring.
	 * @param OutTrunkBounds The measured trunk, invalid when the collision itself was thin or nothing was found.
	 * @return False when the obstacle is wide where a soldier stands against it.
	 */
	bool Explain_TryBuildObstacleRing(
		const FOverlapResult& Overlap,
		const FBox& CollisionBounds,
		TArray<FCoverFocusedSample>& OutSamples,
		FBox& OutTrunkBounds) const;

	/**
	 * @brief Lists the obstacles around a location and how the scanner treats each of them.
	 * @param GroundLocation Location being explained.
	 * @param OutThinObstacleSamples Ring of probes of the nearest thin obstacle, empty when there is none.
	 */
	void Explain_LogObstaclesNear(
		const FVector& GroundLocation,
		TArray<FCoverFocusedSample>& OutThinObstacleSamples);

	// Explains why the prone rule does or does not give cover in one direction.
	FString Explain_ProneCover(
		const UNavigationSystemV1& NavigationSystem,
		const ANavigationData& NavigationData,
		const FVector& ProtectedLocation,
		const FVector& SearchDirection,
		const FCoverTraceObservation& LowerTrace,
		const FCoverTraceObservation& CrouchTrace);

	/**
	 * @brief Probes one position in one direction the way a scan does and says what came of it.
	 * @param NavigationSystem Current world navigation system.
	 * @param NavigationData Character nav data selected by the registry.
	 * @param ProtectedLocation Navigable position the probe is fired from.
	 * @param SearchDirection Direction of the probe.
	 * @return Human-readable result: the cover type found or the check that rejected it.
	 */
	FString Explain_ProbeDirection(
		const UNavigationSystemV1& NavigationSystem,
		const ANavigationData& NavigationData,
		const FVector& ProtectedLocation,
		const FVector& SearchDirection);

	/**
	 * @brief Runs the standing-side checks of a scan one by one to find the first that fails.
	 * @param NavigationSystem Current world navigation system.
	 * @param NavigationData Character nav data selected by the registry.
	 * @param ProtectedLocation Navigable position behind the high cover.
	 * @param CoverFacingDirection Direction from that position toward the cover.
	 * @param SideDirection Left or right of that direction.
	 * @return "ok" or the reason this side gets no standing point.
	 */
	FString Explain_ProbeStandingSide(
		const UNavigationSystemV1& NavigationSystem,
		const ANavigationData& NavigationData,
		const FVector& ProtectedLocation,
		const FVector& CoverFacingDirection,
		const FVector& SideDirection);

	/**
	 * @brief Projects a sample the way a scan does and explains every direction it would probe.
	 * @param Label Prefix for the log lines of this sample.
	 * @param PlannedLocation Position before navmesh projection.
	 * @param AimLocation Spot an aimed probe looks at; ignored when bAimed is false.
	 * @param bAimed False probes the eight grid directions, true only toward AimLocation.
	 */
	void Explain_ProbeSample(const FString& Label, const FVector& PlannedLocation, const FVector& AimLocation, bool bAimed);
};
