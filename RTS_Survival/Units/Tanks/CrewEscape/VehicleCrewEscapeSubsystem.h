// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "RTS_Survival/Units/Tanks/CrewEscape/CrewEscapeTypes.h"
#include "RTS_Survival/Units/Ragdoll/RTSBodyFootprint.h"

#include "VehicleCrewEscapeSubsystem.generated.h"

class ACrewEscapeProxy;
class ASquadController;
class ASquadUnit;
class UAnimMontage;
class UAnimSequence;
class UCrewEscapeSettings;
class UStaticMeshComponent;
struct FStreamableHandle;

/** Where a crew member is in his escape. */
enum class ECrewEscapeePhase : uint8
{
	Waiting,
	Emerge,
	JumpOff,
	Flight,
	Land,
	Crawl,
	// Unseen death: no animation, he appears at his rest point after a delay.
	Unseen,
	Done,
};

/** How a clip phase places the soldier vertically. */
enum class ECrewEscapeHeight : uint8
{
	// Clip root as authored, relative to the hatch socket (roof emerges).
	FromAnchor,
	// On the ground under him, plus the clip root's height above its own end (landings, crawling).
	OnGround,
	// From the anchor, with the clip's way down stretched or squeezed to end on the ground (doors, side hatches).
	DownToGround,
};

/** One crew hatch socket on the wreck. */
struct FCrewHatch
{
	TWeakObjectPtr<UStaticMeshComponent> Component;
	FName SocketName;
	ECrewHatchKind Kind = ECrewHatchKind::TurretTop;
	int32 Uses = 0;
	// Set on first use: the navmesh near his rest point decides whether the hatch can be used at all.
	bool bChecked = false;
	bool bUsable = false;
	FVector RestEstimate = FVector::ZeroVector;
	float LastStartDelay = 0.f;
};

/** One crew member leaving the wreck. */
struct FCrewEscapee
{
	int32 HatchIndex = INDEX_NONE;
	ECrewHatchKind Kind = ECrewHatchKind::TurretTop;
	TWeakObjectPtr<ASquadUnit> Unit;
	TWeakObjectPtr<ACrewEscapeProxy> Proxy;
	float StartDelay = 0.f;
	ECrewEscapeePhase Phase = ECrewEscapeePhase::Waiting;
	float PhaseTime = 0.f;
	float PhaseDuration = 0.f;

	// Current clip phase.
	TWeakObjectPtr<UAnimSequence> Clip;
	// Seconds of the clip skipped at its start (a still hold that would show as a pop at the hatch).
	float ClipStartTime = 0.f;
	// Emerges: where he starts relative to the authored path (down into a roof hatch, back inside a doorway, under
	// the hull for crawls), eased out over EmergeEaseSeconds so he never appears out of nothing.
	FVector EmergeStartOffset = FVector::ZeroVector;
	float EmergeEaseSeconds = 0.f;
	// Roof climbs play the stretch where his head passes the rim slower (RoofClimbSlow* in the .cpp).
	bool bSlowRoofClimb = false;
	// FanYaw is already part of FacingYaw (ground exits add it at the emerge, roof exits after it).
	bool bFanApplied = false;
	ECrewEscapeHeight HeightMode = ECrewEscapeHeight::FromAnchor;
	FVector Anchor = FVector::ZeroVector;
	float FacingYaw = 0.f;
	float DownScale = 1.f;

	// Flight from the roof to the ground.
	FVector FlightStart = FVector::ZeroVector;
	FVector FlightEnd = FVector::ZeroVector;
	float FlightApexZ = 0.f;
	float FlightRiseSeconds = 0.f;
	TWeakObjectPtr<UAnimSequence> LandClip;

	FVector Location = FVector::ZeroVector;
	int32 CrawlCycles = 0;
	// How far the crawl has turned off his exit line to go round thrown bodies (degrees, capped).
	float CrawlSteerYaw = 0.f;
	// The last steer, shown as a short turn at the start of the crawl cycle instead of a snap.
	float TurnBlendYaw = 0.f;
	// Thrown bodies and corpses near him when his current crawl cycle began, and his closest pass to the edge of any
	// of them (logged at the reveal as body_min_cm; negative when he crawled over one).
	TArray<FRTSBodyFootprint> CrawlBodies;
	float MinBodyDistanceCm = TNumericLimits<float>::Max();
	// The hatch's own outward line, before any fan or steer: his start inside the hull is set back along it, so a
	// turned exit still starts under the hull or in the doorway, not beside them.
	float ExitYaw = 0.f;
	// A second man out of the same hatch turns this far off the first man's line once out, so they do not end stacked.
	float FanYaw = 0.f;
	bool bRevealed = false;
	float NextPoseLogSeconds = 0.f;
	// The real soldier's lying loop while shocked.
	TWeakObjectPtr<UAnimMontage> LyingMontage;
};

/** One vehicle's surviving crew, from the wreck spawning until the squad can be ordered. */
struct FCrewEscapeRun
{
	int32 RunId = 0;
	FRandomStream AssignmentRolls;
	float RollAssignment(const float Minimum, const float Maximum) const
	{
		return bCopy || bPendingNote ? AssignmentRolls.FRandRange(Minimum, Maximum) : FMath::FRandRange(Minimum, Maximum);
	}
	bool bCopy = false;
	bool bPendingNote = false;
	FCrewEscapeRequest Request;
	TWeakObjectPtr<AActor> Wreck;
	TWeakObjectPtr<ASquadController> Squad;
	TArray<FCrewHatch> Hatches;
	TArray<FCrewEscapee> Escapees;
	// Hull outline: a box in the wreck's yaw-only frame.
	FTransform FootprintFrame = FTransform::Identity;
	FBox FootprintBox = FBox(ForceInit);
	float ElapsedSeconds = 0.f;
	bool bSquadReady = false;
	bool bShockApplied = false;
	// When the last man was revealed: the men lie until UBehSquadShocked::GetLyingSeconds after it, then get up.
	float LastRevealSeconds = 0.f;
	bool bStandingUp = false;
	// Near the end of the stand-up the men leave their cover pose, so the shock's end finds them standing.
	float CoverReleaseSeconds = 0.f;
	bool bCoverReleased = false;
	bool bFinished = false;
	// The death left no wreck with hatches: the men appear thrown clear around where the vehicle died.
	bool bNoWreck = false;
};

/** A death whose event spawned no wreck with hatches; waits briefly for a late wreck before the wreck-less escape. */
struct FCrewEscapePendingWreckless
{
	TSharedPtr<FCrewEscapeRequest> Request;
	float SecondsLeft = 0.f;
};

/**
 * @brief Lets some of a dead vehicle's crew bail out of its wreck as a small squad: rolls the survivors, picks hatch
 * sockets (CrewHatch_<Kind>_<n>) on the wreck meshes, spawns the crew squad hidden, plays each man's escape on a
 * look-alike proxy, reveals him lying prone and keeps the squad shocked until 4 s after the last man is out.
 * ATankMaster calls OnWreckActorSpawned for every actor its death spawns; nothing to set up.
 * Design: Docs/Units/Vehicles/VehicleCrewEscape.md. Tuning: UCrewEscapeSettings.
 */
UCLASS()
class UVehicleCrewEscapeSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static void NetCopy_PlayEscape(const struct FRTSNetEventPlayArgs& Args);
	/**
	 * @brief Hands a spawned death actor to the escape; the first actor of the death that has hatch sockets takes it.
	 * @param SpawnedActor An actor spawned by the vehicle's death (wreck, debris, ...).
	 * @param Request The death, read as the vehicle died; shared by every actor of that death.
	 */
	static void OnWreckActorSpawned(AActor* SpawnedActor, const TSharedRef<FCrewEscapeRequest>& Request);

	/**
	 * @brief For vehicles whose BP_OnUnitDies spawns the wreck itself (nomadic trucks): the first of the actors that
	 * event spawned with hatch sockets takes the escape; actors without hatches are skipped silently.
	 * When nothing took it and no wreck spawn is pending, the death left no wreck (HQ and Experimental trucks): after a
	 * short wait for a late wreck the crew is thrown clear around where the vehicle died instead.
	 * @param World The dying vehicle's world.
	 * @param SpawnedDuringDeath Every actor spawned while BP_OnUnitDies ran, fully constructed by now.
	 * @param Request The death, read as the vehicle died.
	 */
	static void OnActorsSpawnedDuringDeath(UWorld& World, const TArray<TWeakObjectPtr<AActor>>& SpawnedDuringDeath,
	                                       const TSharedRef<FCrewEscapeRequest>& Request);

	/**
	 * @brief Rolls the survivors and starts their escape from this wreck.
	 * @return False when nobody gets out (rolled none, no usable hatch, no squad class).
	 */
	bool StartEscape(AActor& Wreck, const FCrewEscapeRequest& Request);

	/** @return Escapes still running (squads not yet controllable). */
	int32 GetActiveRunCount() const { return M_Runs.Num(); }

	/** @return Hatch sockets on an actor's static meshes, for audits. */
	static void GatherHatches(const AActor& Wreck, TArray<FCrewHatch>& OutHatches);

	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickable() const override;

private:
	TArray<FCrewEscapeRun> M_Runs;
	int32 M_NextRunId = 1;
	// Deaths without a wreck, waiting a moment for a late one.
	TArray<FCrewEscapePendingWreckless> M_PendingWreckless;

	// Keeps the crew squads and clips loaded for the whole match, so an escape never waits or hitches on a load.
	TSharedPtr<FStreamableHandle> M_PreloadHandle;

	// ---- Start ----
	void TickPendingWreckless(float DeltaTime);
	/** Rolls the survivors of a death without a wreck and throws them clear around where the vehicle died. */
	bool StartEscapeWithoutWreck(const FCrewEscapeRequest& Request);
	/** Spawns the run's squad and keeps the run; shared by both starts. */
	bool LaunchRun(FCrewEscapeRun& Run);
	int32 RollSurvivors(const FCrewEscapeRequest& Request, int32& OutTurretSurvivors) const;
	int32 RollRegularSurvivors(ECrewEscapeSizeClass SizeClass) const;
	int32 RollCookOffHullSurvivors(ECrewEscapeSizeClass SizeClass) const;
	void FilterHatchesForDeath(FCrewEscapeRun& Run) const;
	void AddTurretRingHatch(FCrewEscapeRun& Run) const;
	void ComputeFootprint(FCrewEscapeRun& Run, const AActor& Wreck) const;
	bool AssignEscapees(FCrewEscapeRun& Run, int32 TurretSurvivors, int32 HullSurvivors) const;
	bool TryAssignOne(FCrewEscapeRun& Run, bool bTurretGroup, bool bAnyGroup) const;
	/** @return Whether the hatch lies more than MaxHatchBelowGroundCm under the ground (logs hatch_underground). */
	bool GetIsBelowGround(const FCrewEscapeRun& Run, const FCrewHatch& Hatch, const FVector& HatchLocation) const;

	bool CheckHatchUsable(FCrewEscapeRun& Run, FCrewHatch& Hatch) const;
	bool GetIsHatchCovered(const FCrewEscapeRun& Run, const FCrewHatch& Hatch, const FVector& HatchLocation) const;
	float MakeStartDelay(FCrewEscapeRun& Run, FCrewHatch& Hatch) const;
	bool SpawnCrewSquad(FCrewEscapeRun& Run);
	void OnCrewSquadLoaded(int32 RunId);

	// ---- Tick ----
	void TryNoteEscape(FCrewEscapeRun& Run) const;
	void TickCopy(FCrewEscapeRun& Run, float DeltaTime);
	void TickRun(FCrewEscapeRun& Run, float DeltaTime);
	void TickEscapee(FCrewEscapeRun& Run, FCrewEscapee& Escapee, float DeltaTime);
	void BeginEscapee(FCrewEscapeRun& Run, FCrewEscapee& Escapee);
	void AdvancePhase(FCrewEscapeRun& Run, FCrewEscapee& Escapee);
	void AdvanceAfterEmerge(FCrewEscapeRun& Run, FCrewEscapee& Escapee);
	void BeginFlight(FCrewEscapeRun& Run, FCrewEscapee& Escapee);
	/**
	 * @brief Slides a jump's landing along the hull edge when a thrown body or corpse lies on it or on the landing
	 * roll.
	 * @param Run The escape run; candidates over the hull footprint are skipped.
	 * @param Escapee The jumping man; his crewmates already down count as bodies.
	 * @param Forward Direction of the jump.
	 * @param LandTravelCm How far the landing clip carries him on from the landing point.
	 * @param InOutLanding The landing point; moved sideways when that gives more room.
	 * @return True when the landing was moved.
	 */
	bool MoveLandingOffBodies(const FCrewEscapeRun& Run, const FCrewEscapee& Escapee, const FVector& Forward,
	                          float LandTravelCm, FVector& InOutLanding) const;
	void BeginLanding(FCrewEscapeRun& Run, FCrewEscapee& Escapee);
	void BeginCrawlCycle(FCrewEscapeRun& Run, FCrewEscapee& Escapee);
	/** @return The highest wreck surface under a hatch (simple collision), e.g. the hull deck under a turret hatch. */
	float GetWreckSurfaceZBelow(const FCrewEscapeRun& Run, const FVector& HatchLocation) const;
	/** @return True while another man is still climbing out of (or pushing off beside) this man's hatch. */
	static bool GetIsHatchStillOccupied(const FCrewEscapeRun& Run, const FCrewEscapee& Escapee);

	/** Testing (rts.CrewEscape.PoseLog): logs how high a roof hatch socket sits above the wreck surface under it. */
	void LogRoofHatchGap(const FCrewEscapeRun& Run, const FCrewHatch& Hatch, const FVector& HatchLocation) const;

	/** Testing (rts.CrewEscape.PoseLog): one RTS_CREW emerge_tick line for this tick of his emerge. */
	static void LogEmergeTick(const FCrewEscapee& Escapee, const ACrewEscapeProxy& Proxy, float ClipTime);

	/** @return The clip time shown PhaseTime seconds into his clip phase (roof climbs play part of it slower). */
	static float GetClipTimeForPhaseTime(const FCrewEscapee& Escapee, float PhaseTime);
	/** @return How many seconds of his clip phase it takes to reach ClipTime; the inverse of the above. */
	static float GetPhaseSecondsForClipTime(const FCrewEscapee& Escapee, float ClipTime);

	/**
	 * Testing (rts.CrewEscape.DebugCorpseOnPath): lays a corpse across his line, DistanceCm ahead of From (20 cm to
	 * his left, so the avoider must pick a side).
	 */
	void LayDebugCorpseAhead(const FCrewEscapeRun& Run, const FCrewEscapee& Escapee, const FVector& From, float Yaw,
	                         float DistanceCm) const;
	/** Testing (rts.CrewEscape.DebugCorpseOnPath): lays a corpse of this man's mesh at a point, e.g. his landing. */
	void LayDebugCorpseAt(const FCrewEscapee& Escapee, const FVector& PelvisLocation, float Yaw) const;

	/**
	 * @brief Turns the next crawl cycle off his line when a thrown body or corpse lies on it; logs RTS_CREW steer.
	 * @return True when a body still lies on every line he may take.
	 */
	bool SteerCrawlAroundBodies(const FCrewEscapeRun& Run, FCrewEscapee& Escapee) const;
	/**
	 * @brief Sets a rear or belly crawl-out further back under the hull when his head would start past the hull edge,
	 * so he does not pop into view on open ground; logs RTS_CREW crawl_out_deeper.
	 */
	void SinkHeadUnderHull(FCrewEscapeRun& Run, FCrewEscapee& Escapee, ACrewEscapeProxy& Proxy);
	/**
	 * @brief Appends the footprints of this run's other men who are already down, so landings and crawls keep off
	 * them as they do off corpses.
	 * @param bOnlyLying Only men lying shocked (revealed); otherwise also men landing or crawling.
	 */
	void AppendCrewmateFootprints(const FCrewEscapeRun& Run, const FCrewEscapee& Self, const FVector& Centre,
	                              float Radius, bool bOnlyLying, TArray<FRTSBodyFootprint>& OutBodies) const;
	/** @brief Appends the footprints of the thrown bodies and corpses whose pelvis lies within Radius of Centre. */
	void GatherBodyFootprints(const FVector& Centre, float Radius, TArray<FRTSBodyFootprint>& OutBodies) const;
	bool BeginClipPhase(FCrewEscapeRun& Run, FCrewEscapee& Escapee, ECrewEscapeePhase Phase,
	                    UAnimSequence* Clip, bool bLoop, ECrewEscapeHeight HeightMode);
	void UpdateClipPhase(const FCrewEscapeRun& Run, FCrewEscapee& Escapee) const;
	void UpdateFlight(FCrewEscapee& Escapee) const;
	void RevealEscapee(FCrewEscapeRun& Run, FCrewEscapee& Escapee, const FVector& FeetLocation, float FacingYaw);
	void FinishRun(FCrewEscapeRun& Run);
	/** Loops the lying clip on a revealed soldier for as long as he is shocked. */
	void PlayShockLying(FCrewEscapee& Escapee) const;
	/** Gets every revealed soldier up at the end of the shock's lying time. */
	void BeginStandUp(FCrewEscapeRun& Run) const;
	/** Takes the standing-up soldiers out of their prone cover pose. */
	void ReleaseCover(FCrewEscapeRun& Run) const;
	void LogRevealedPose(const FCrewEscapeRun& Run, FCrewEscapee& Escapee) const;
	static FVector GetFanOffset(const FCrewEscapee& Escapee);
	void AbortRun(FCrewEscapeRun& Run, const TCHAR* Reason);

	// ---- Geometry ----
	bool GetHatchWorldTransform(const FCrewEscapeRun& Run, const FCrewHatch& Hatch, FVector& OutLocation,
	                            float& OutYaw) const;
	float GetDistanceToLeaveFootprint(const FCrewEscapeRun& Run, const FVector& Point, float Yaw) const;
	float GetDistanceOutsideFootprint(const FCrewEscapeRun& Run, const FVector& Point) const;
	bool TraceGroundZ(const FCrewEscapeRun& Run, const FVector& Point, float& OutGroundZ) const;
	bool ProjectRestPoint(const FVector& Point, FVector& OutPoint) const;
	FVector EstimateRestPoint(const FCrewEscapeRun& Run, const FVector& HatchLocation, float Yaw) const;

	FCrewEscapeRun* FindRun(int32 RunId);
	UAnimSequence* PickClip(const TArray<TSoftObjectPtr<UAnimSequence>>& Clips) const;
	static FVector GetClipRootLocation(const UAnimSequence& Clip, float Time);
	static float GetClipRootYaw(const UAnimSequence& Clip, float Time);
	static bool GetIsRoofKind(ECrewHatchKind Kind);
	static bool GetIsTurretGroupKind(ECrewHatchKind Kind);
};
