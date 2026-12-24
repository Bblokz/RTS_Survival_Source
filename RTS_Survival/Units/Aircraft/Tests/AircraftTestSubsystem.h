// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "RTS_Survival/Buildings/BuildingExpansion/B4HowitzerPit/Tests/B4HowitzerCaptureRig.h"

#include "AircraftTestSubsystem.generated.h"

class AAircraftMaster;
class ACPPTurretsMaster;
class ANomadicVehicle;
class ASquadController;
class ASquadUnit;
class UGlobalAbility;
enum class EAircraftLandingState : uint8;

UENUM()
enum class EAircraftTestPhase : uint8
{
	Inactive,
	WaitingForStart,
	// -AntiAirValidate: player AA units must find, fire at and damage an enemy aircraft circling over them.
	AntiAirEngaging,
	// The same units, the aircraft gone, must turn on an enemy tank: anti-air guns fire at ground targets too.
	AntiAirGroundEngaging,
	// -AircraftDeathValidate: every aircraft is shot down in the air and must burn, crash with its speed and break up.
	AircraftDeathRunning,
	// -AircraftVtoValidate: a parked aircraft must take off vertically on its montages and fire its guns.
	AircraftVtoRunning,
	// -AircraftStrafeValidate: the player's Ho 229 strafing global ability must bring two Ho 229s that fire.
	AircraftStrafeRunning,
	// -AircraftDropValidate: the German vehicle drop abilities must land every vehicle they promise, in its exact variant.
	AircraftDropRunning,
	// -AircraftBaseTakeOffValidate: an aircraft parked in an airbase bay takes off, flies out, lands back and takes off again.
	AircraftBaseTakeOffRunning,
	// -AircraftTerrainFollowValidate: an airborne aircraft flies over the bumpiest route from the anchor and keeps its
	// clearance above the ground; then an attack dive, which terrain following must leave alone.
	AircraftTerrainFollowRunning,
	// -AircraftFlightValidate: an airborne aircraft flies sharp turns, an attack, idles and re-acquires a target; its
	// speed, sideslip, turn smoothness and dive height are measured.
	AircraftFlightRunning,
	// -AircraftVtolEnginesValidate: each drop plane flies in, lands, waits and flies off; its radixite VTOL engines must
	// lie flat in cruise, turn down when landed (clear of the ground) and lie flat again after take-off.
	AircraftVtolEnginesRunning,
	// -HortenTankKillValidate: one Ho 229 at a time makes one run at a T-34; the tank must be dead after that first run.
	HortenTankKillRunning,
	// -Il2AttackRunValidate: a pair of Il-2s strafes one tank; the first pass and the turn back are measured.
	Il2AttackRunRunning,
	Finished
};

UENUM()
enum class EAircraftFlightTestStep : uint8
{
	Settling,
	// Move orders that force a 90 degree, a 180 degree and a sharp 135 degree turn.
	TurnRight,
	TurnBack,
	TurnSharpLeft,
	// Attack on an enemy vehicle; it is removed once the first dive is over, so the attack ends.
	Attacking,
	// No order: the aircraft goes over into its idle circle.
	IdleAfterAttack,
	// A second enemy appears behind the aircraft: the idle aircraft must find it and attack it on its own.
	Reacquiring,
	// A third enemy right ahead and close: too close to dive on at once, the aircraft must come back for it.
	AttackingClose,
	// A fourth enemy drives across the aircraft's path: the dive must still start aligned on it.
	AttackingMoving,
	Done
};

/** What -AircraftFlightValidate measured over one step of the flight. */
USTRUCT()
struct FAircraftFlightStepMetrics
{
	GENERATED_BODY()

	int32 Frames = 0;
	// Speed over the ground divided by the aircraft's cruise speed.
	float LowestSpeedRatio = BIG_NUMBER;
	double SpeedRatioSum = 0.0;
	// Fastest speed so far in the step, and the largest fall below it: what a turn costs in speed.
	float HighestSpeedRatio = 0.f;
	float LargestSpeedDrop = 0.f;
	// Angle between the nose and the flight direction, both flattened (degrees).
	float LargestSlipDeg = 0.f;
	// Change of the yaw rate per second (deg/s²): high values are visible snaps in the turn.
	float LargestYawAccelerationDeg = 0.f;
	float LargestYawRateDeg = 0.f;
	float LargestRollRateDeg = 0.f;
	// Largest bank to the right and to the left: both large in one step means the bank reversed (an S-turn).
	float LargestRightRollDeg = 0.f;
	float LargestLeftRollDeg = 0.f;
	float LowestAboveGround = BIG_NUMBER;
	// Dives: turn rate when a dive starts and how far the heading swings during it (degrees); a dive that starts
	// mid-turn fires banked and off its target.
	int32 DiveCount = 0;
	// Seconds from the step's start to its first dive (-1 without one).
	float SecondsToFirstDive = -1.f;
	float LargestDiveStartYawRateDeg = 0.f;
	float LargestDiveHeadingSweepDeg = 0.f;
};

/** The aircraft of -AircraftFlightValidate and what was measured per step. */
USTRUCT()
struct FAircraftFlightUnderTest
{
	GENERATED_BODY()

	UPROPERTY()
	TWeakObjectPtr<AAircraftMaster> Aircraft;

	UPROPERTY()
	TWeakObjectPtr<AActor> Target;

	EAircraftFlightTestStep Step = EAircraftFlightTestStep::Settling;
	float StepStartSeconds = 0.f;
	float MaxMoveSpeed = 0.f;
	bool bHasLastSample = false;
	float LastYaw = 0.f;
	float LastRoll = 0.f;
	float LastYawRate = 0.f;
	bool bHasLastYawRate = false;
	bool bSawDive = false;
	bool bSawIdle = false;
	bool bWasDiving = false;
	float DiveStartYaw = 0.f;
	float ClosestTargetDistance = BIG_NUMBER;
	float FarthestTargetDistance = 0.f;
	TArray<FAircraftFlightStepMetrics> StepMetrics;
	// One row per frame: written to Saved/AircraftFlightQA/<label>.csv at the end.
	TArray<FString> CsvRows;
};

UENUM()
enum class EAircraftVtoTestStep : uint8
{
	// Parked; BeginPlay, the anim instance and the weapons settle before the checks.
	Settling,
	TakingOff,
	Firing,
	Done
};

/** One drop plane of -AircraftVtolEnginesValidate and what was seen of its engines. */
USTRUCT()
struct FAircraftVtolEnginesUnderTest
{
	GENERATED_BODY()

	FString Label;
	FString ClassPath;

	UPROPERTY()
	TWeakObjectPtr<AAircraftMaster> Aircraft;

	float StartSeconds = 0.f;
	// When the plane first stood on the ground, and when it was airborne again after; -1 until then.
	float LandedSeconds = -1.f;
	float AirborneAgainSeconds = -1.f;
	float MaxPitch = -1000.f;
	float MinPitchAfterTakeOff = 1000.f;
	float LastPitchAfterTakeOff = 1000.f;
	bool bParked = false;
	bool bCapturedRetreat = false;
	float CruiseRotorPhase = -1.f;
	bool bCheckedRotor = false;
	bool bSampledCruise = false;
	bool bSampledLanded = false;
	bool bCapturedLanding = false;
};

/** The aircraft of -AircraftVtoValidate and what was seen of its take-off. */
USTRUCT()
struct FAircraftVtoUnderTest
{
	GENERATED_BODY()

	FString ClassPath;
	// Landing gear bone the wing-rotor animations fold away in flight; NAME_None skips the gear checks.
	FName GearBone = NAME_None;

	UPROPERTY()
	TWeakObjectPtr<AAircraftMaster> Aircraft;

	EAircraftVtoTestStep Step = EAircraftVtoTestStep::Settling;
	float StepStartSeconds = 0.f;
	float StartZ = 0.f;
	bool bSawVerticalTakeOff = false;
	bool bSawTakeOffMontage = false;
	int32 MagazineBeforeAttack = 0;
};

UENUM()
enum class EAircraftBaseTakeOffStep : uint8
{
	WaitingForAirbase,
	// Parked in its bay; BeginPlay, the anim instance and the bay settle before the move order.
	Settling,
	TakingOff,
	// Airborne after the first take-off: the hand-over to normal flight must not jolt the height.
	FlyingOut,
	ReturningToBase,
	SecondTakeOff,
	Done
};

/** The aircraft of -AircraftBaseTakeOffValidate and what was seen of its take-offs and landing. */
USTRUCT()
struct FAircraftBaseTakeOffUnderTest
{
	GENERATED_BODY()

	UPROPERTY()
	TWeakObjectPtr<ANomadicVehicle> Airbase;

	UPROPERTY()
	TWeakObjectPtr<AAircraftMaster> Aircraft;

	EAircraftBaseTakeOffStep Step = EAircraftBaseTakeOffStep::WaitingForAirbase;
	float StepStartSeconds = 0.f;
	FVector BayLocation = FVector::ZeroVector;
	float ParkedZ = 0.f;
	float LastZ = 0.f;
	float LargestZStepPerSecond = 0.f;
	float HeightAboveGroundAtAirborne = 0.f;
	bool bSawVerticalTakeOff = false;
};

UENUM()
enum class EAircraftTerrainFollowTestStep : uint8
{
	// Airborne at the route start; the clearance is captured.
	Settling,
	FlyingRoute,
	AttackDiving,
	Done
};

/** The aircraft of -AircraftTerrainFollowValidate and what was measured over the route. */
USTRUCT()
struct FAircraftTerrainFollowFlightUnderTest
{
	GENERATED_BODY()

	UPROPERTY()
	TWeakObjectPtr<AAircraftMaster> Aircraft;

	EAircraftTerrainFollowTestStep Step = EAircraftTerrainFollowTestStep::Settling;
	float StepStartSeconds = 0.f;
	FVector RouteStart = FVector::ZeroVector;
	FVector RouteEnd = FVector::ZeroVector;
	float RouteLowestGroundZ = 0.f;
	float RouteHighestGroundZ = 0.f;
	float Clearance = 0.f;
	float LastZ = 0.f;
	float LowestAircraftZ = BIG_NUMBER;
	float HighestAircraftZ = -BIG_NUMBER;
	float LowestAboveGround = BIG_NUMBER;
	float HighestAboveGround = -BIG_NUMBER;
	float FastestVerticalRate = 0.f;
	float NextSampleLogSeconds = 0.f;
	int32 DiveFrames = 0;
	int32 DiveFramesWithTerrainMotion = 0;
	float LastDiveSeconds = -1.f;
	FVector AttackPoint = FVector::ZeroVector;
};

/** One anti-air unit under test and what its turrets did against the aircraft. */
USTRUCT()
struct FAntiAirUnitUnderTest
{
	GENERATED_BODY()

	FString Label;
	FString ClassPath;

	UPROPERTY()
	TWeakObjectPtr<AActor> Unit;

	UPROPERTY()
	TArray<TWeakObjectPtr<ACPPTurretsMaster>> Turrets;

	// Magazine of every weapon of every turret at the last count; a drop is a shot.
	TArray<int32> LastMagazineCounts;
	// Rounds it must fire at the aircraft to count as engaging it, so one stray round is not enough.
	int32 ShotsNeeded = 3;
	int32 ShotsWhileTargetingAircraft = 0;
	int32 ShotsWhileTargetingGround = 0;
	bool bHasTargetedAircraft = false;
	bool bHasTargetedGround = false;
	float FirstTargetedSeconds = -1.f;
	FString LastTargetName;
};

/**
 * @brief -AntiAirLeadCompare=<seconds>: once every anti-air unit engages (or after a warm-up), RTS.AntiAir.LeadAim
 * alternates off and on in windows of that length; damage per shot of each setting is summed and compared at the end.
 */
struct FAntiAirLeadCompareState
{
	float WindowSeconds = 0.f;
	bool bStarted = false;
	int32 WindowIndex = 0;
	float WindowStartSeconds = 0.f;
	int32 WindowStartShots = 0;
	float WindowStartDamage = 0.f;
	// Shots of every anti-air unit (same order as M_AntiAirUnits) when the window started.
	TArray<int32> WindowStartShotsPerUnit;
	// Index 0: lead aiming off; index 1: on.
	int32 ShotsPerSetting[2] = {0, 0};
	float DamagePerSetting[2] = {0.f, 0.f};
};

UENUM()
enum class EAircraftDeathTestStep : uint8
{
	// The airbase it parks in unpacks into its building first.
	WaitingForAirbase,
	Flying,
	Falling,
	WaitingForCleanup,
	Done
};

/** One aircraft that is shot down by the death test and what was seen of its fall. */
USTRUCT()
struct FAircraftDeathUnderTest
{
	GENERATED_BODY()

	FString Label;
	FString ClassPath;
	bool bExpectWingFire = false;
	// Parked on the ground: no fall, it must break up where it stands.
	bool bSpawnLanded = false;
	// Parked in a bay of an unpacked airbase: its pieces must stay inside the building, on the bay floor.
	bool bParkInAirbase = false;
	uint8 OwningPlayer = 2;

	UPROPERTY()
	TWeakObjectPtr<ANomadicVehicle> Airbase;

	FVector BayLocation = FVector::ZeroVector;

	UPROPERTY()
	TWeakObjectPtr<AAircraftMaster> Aircraft;

	EAircraftDeathTestStep Step = EAircraftDeathTestStep::Flying;
	float StepStartSeconds = 0.f;
	float KilledSeconds = -1.f;
	float ImpactSeconds = -1.f;
	FVector LocationAtDeath = FVector::ZeroVector;
	float HorizontalSpeedAtDeath = 0.f;
	FVector VelocityAtDeath = FVector::ZeroVector;
	FVector ImpactLocation = FVector::ZeroVector;
	float GroundZ = 0.f;
	float ActorClearedSeconds = -1.f;
	bool bCheckedParkedSpread = false;

	UPROPERTY()
	TWeakObjectPtr<AActor> Wreck;
	int32 NextCaptureIndex = 0;
};
/** Steps of the suppression probe of -AircraftStrafeValidate -AircraftStrafeTargets=Infantry. */
enum class ESquadSuppressionProbeStep : uint8
{
	NotStarted,
	WaitingForSoldiers,
	Walking,
	Suppressed,
	WaitingForRelease,
	ResumedOrder,
	Done
};

/**
 * @brief A squad of the strafing player far from the strafe, suppressed straight through its behaviour component
 * while it walks: checks the suppression behaviour on its own, without an aircraft, and that it lets the squad go.
 */
USTRUCT()
struct FSquadSuppressionProbe
{
	GENERATED_BODY()

	UPROPERTY()
	TWeakObjectPtr<AActor> Squad;

	ESquadSuppressionProbeStep Step = ESquadSuppressionProbeStep::NotStarted;
	float StepStartSeconds = 0.f;
	FVector StartLocation = FVector::ZeroVector;
	// The squad walks to the first; the second is ordered while it is suppressed and must wait for the end.
	FVector FirstDestination = FVector::ZeroVector;
	FVector SecondDestination = FVector::ZeroVector;
	// Soldier locations at the start of whatever the current step measures.
	TArray<FVector> SoldierLocations;
	bool bHasSettledBaseline = false;
};

/** What suppression did to the strafed squads of -AircraftStrafeTargets=Infantry, sampled every frame. */
USTRUCT()
struct FStrafeSuppressionSamples
{
	GENERATED_BODY()

	UPROPERTY()
	TArray<TWeakObjectPtr<AActor>> SquadsSeenSuppressed;

	int32 SuppressedSoldierSamples = 0;
	// Suppressed soldiers whose weapon was free to fire: must stay zero.
	int32 UnblockedFireSamples = 0;
	// Suppressed soldiers down in their pose, and of those the ones lying prone (not the crouch fallback).
	int32 LyingSoldierSamples = 0;
	int32 ProneSamples = 0;
	float MaxDisplacementWhileLyingCm = 0.f;
	// Where each suppressed soldier lay when first seen down; dropped when he is no longer suppressed.
	TMap<TWeakObjectPtr<ASquadUnit>, FVector> LyingLocations;
};

/**
 * @brief Map tests for aircraft, started from the command line on a map with open ground (UT_Nomadics):
 * -AntiAirValidate spawns the player's anti-air units around the camera and an enemy aircraft circling over them;
 * every unit must target the aircraft and fire at it. -AircraftDeathValidate shoots every aircraft down in flight
 * and checks the burning crash and the breakup. -AircraftVtoValidate parks one aircraft (the Ho 229 unless
 * -AircraftVtoClass=<path under Blueprints/Aircraft/> names another), takes off and fires at the ground.
 * -AircraftStrafeValidate runs the player's Ho 229 strafing global ability on the anchor.
 * -AircraftDropValidate runs the German vehicle drop abilities around the anchor.
 * Logs RTS_AIRCRAFT_TEST; not in shipping.
 */
UCLASS()
class UAircraftTestSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }

private:
	EAircraftTestPhase M_Phase = EAircraftTestPhase::WaitingForStart;
	float M_PhaseStartSeconds = -1.f;
	float M_NextStatusSeconds = 0.f;
	int32 M_FailedCheckCount = 0;
	int32 M_PassedCheckCount = 0;
	FVector M_Anchor = FVector::ZeroVector;

	UPROPERTY()
	TArray<FAntiAirUnitUnderTest> M_AntiAirUnits;

	UPROPERTY()
	TWeakObjectPtr<AAircraftMaster> M_TargetAircraft;

	float M_TargetAircraftDamageTaken = 0.f;
	FAntiAirLeadCompareState M_AntiAirLeadCompare;

	UPROPERTY()
	TWeakObjectPtr<AActor> M_GroundTarget;

	UPROPERTY()
	TArray<FAircraftDeathUnderTest> M_DeathAircraft;

	int32 M_DeathAircraftIndex = 0;

	UPROPERTY()
	FAircraftVtoUnderTest M_VtoAircraft;

	UPROPERTY()
	TArray<FAircraftVtolEnginesUnderTest> M_VtolPlanes;
	// The plane of M_VtolPlanes in flight; they fly one after the other over the anchor.
	int32 M_VtolPlaneIndex = -1;

	// -AircraftStrafeValidate: magazine of every strafing aircraft when first seen; a drop is a shot.
	TMap<TWeakObjectPtr<AAircraftMaster>, int32> M_StrafeAircraftFirstMagazines;
	int32 M_StrafeMostAircraftSeen = 0;
	bool bM_StrafeAnyFired = false;
	// World time the first measured MG round left a gun; the QA window runs from here.
	float M_StrafeFirstShotSeconds = -1.f;
	// Last time the strafing aircraft's flight state was logged.
	float M_StrafeLastFlightLogSeconds = -1.f;
	// Screenshots of the strafe taken so far, from a camera placed over the target when the first round is fired.
	int32 M_StrafeScreenshotCount = 0;
	TWeakObjectPtr<AActor> M_StrafeCamera;
	// Enemy armoured cars put on the strafe line once the first aircraft's approach is known, and their start health.
	TArray<TWeakObjectPtr<AActor>> M_StrafeTargets;
	TArray<float> M_StrafeTargetStartHealth;
	bool bM_StrafeTargetsPlaced = false;
	// -AircraftStrafeTargets=Infantry: enemy squads instead; their soldiers join M_StrafeTargets once they exist.
	TArray<TWeakObjectPtr<AActor>> M_StrafeTargetSquads;
	bool bM_StrafeSoldiersRecorded = false;
	UPROPERTY()
	FSquadSuppressionProbe M_SuppressionProbe;
	UPROPERTY()
	FStrafeSuppressionSamples M_StrafeSuppression;
	// Load during the QA window: the most strafe impact particles alive at once, and the frame times.
	int32 M_StrafePeakLiveParticles = 0;
	// VFX showcase while the aircraft fly in: synthetic strafe bands drawn straight into the impact batcher.
	float M_StrafeShowcaseImpactBudget = 0.f;
	int32 M_StrafeShowcaseScreenshotCount = 0;
	float M_StrafeWorstFrameSeconds = 0.f;
	double M_StrafeFrameSecondsSum = 0.0;
	int32 M_StrafeFrameCount = 0;

	// -AircraftDropValidate: nothing else holds the running abilities, and their load callbacks outlive StartAircraftDrop.
	UPROPERTY()
	TArray<TObjectPtr<UGlobalAbility>> M_DropAbilities;
	int32 M_DropMostAircraftSeen = 0;

	// -HortenTankKillValidate: trials flown one after the other (HortenTankKillTest.cpp).
	int32 M_TankKillTrial = -1;
	float M_TankKillTrialStart = 0.f;
	float M_TankKillDiveStart = -1.f;
	float M_TankKillDiveEnd = -1.f;
	float M_TankKillStartHealth = 0.f;
	int32 M_TankKillStartMagazine = 0;
	int32 M_TankKillCaptureCount = 0;
	bool bM_TankKillOrdered = false;
	TArray<FString> M_TankKillSurvivors;
	TWeakObjectPtr<AAircraftMaster> M_TankKillAircraft;
	TWeakObjectPtr<AActor> M_TankKillTarget;

	// -Il2AttackRunValidate: trials flown one after the other (Il2AttackRunTest.cpp).
	struct FIl2AttackRunState
	{
		struct FAircraftRun
		{
			TWeakObjectPtr<AAircraftMaster> Actor;
			int32 StartRockets = 0;
			bool bIsDiving = false;
			TArray<float> DiveStarts;
			TArray<float> DiveEnds;
		};
		struct FTotals
		{
			int32 Trials = 0;
			int32 Kills = 0;
			float DamageShare = 0.f;
		};

		int32 Trial = 0;
		float StartTime = 0.f;
		bool bIsOrdered = false;
		bool bIsWaitingForNextTrial = false;
		TWeakObjectPtr<AActor> Tank;
		FAircraftRun Aircraft[2];
		float StartHealth = 0.f;
		float HealthAfterFirstPass = -1.f;
		int32 RocketsInFirstPass = 0;
		int32 CaptureCount = 0;
		bool bIsCapturingRun = false;

		FTotals PanzerIVTotals;
		FTotals TigerTotals;
		int32 FewestRockets = MAX_int32;
		int32 MissedSecondDives = 0;

		void StartTrial(const float Now)
		{
			StartTime = Now;
			bIsOrdered = false;
			bIsWaitingForNextTrial = false;
			for (FAircraftRun& Run : Aircraft)
			{
				Run = FAircraftRun();
			}
			HealthAfterFirstPass = -1.f;
			RocketsInFirstPass = 0;
			CaptureCount = 0;
			bIsCapturingRun = false;
		}
	};
	FIl2AttackRunState M_Il2Run;

	// -AircraftDeathCapture=<folder>: offscreen pictures of every crash.
	FB4HowitzerCaptureRig M_CaptureRig;

	void Check(const bool bCondition, const FString& Description, const FString& Details = FString());
	float GetNow() const;
	void EnterPhase(EAircraftTestPhase NewPhase);
	void Finish();

	void TickWaitingForStart();
	bool FindAnchor(FVector& OutAnchor) const;
	bool GetGroundAt(const FVector2D& Location2D, FVector& OutGround) const;

	/**
	 * @brief Spawns a unit Blueprint for the given player the way a trained unit appears, with the owner set
	 * before BeginPlay so its weapons, vision and registration are those of that player.
	 * @param ClassPath Blueprint class path ending in _C.
	 * @param Transform Where the unit appears.
	 * @param OwningPlayer 1 for the player, 2 for the enemy.
	 * @return The spawned unit or nullptr.
	 */
	AActor* SpawnUnitForPlayer(const FString& ClassPath, const FTransform& Transform, uint8 OwningPlayer) const;

	// ---------------- Anti-air ----------------
	void StartAntiAir();
	void SpawnAntiAirUnits();
	void SpawnTargetAircraft();
	void TickAntiAir();
	void CollectTurrets(FAntiAirUnitUnderTest& Unit) const;
	/** @return Rounds the unit's turrets fired since the last count. */
	int32 CountShots(FAntiAirUnitUnderTest& Unit) const;
	void KeepTargetAircraftAlive();
	void StartAntiAirGround();
	void TickAntiAirGround();
	void FinishAntiAirGround();
	void LogAntiAirStatus() const;
	void FinishAntiAir();
	/** @return Rounds every anti-air unit has fired at the aircraft so far. */
	int32 GetAntiAirShotsAtAircraft() const;
	/** @return True once every -AntiAirLeadCompare window has run and the comparison is logged. */
	bool TickAntiAirLeadCompare();
	void BeginAntiAirLeadCompareWindow(int32 WindowIndex, int32 ShotsSoFar);
	void FinishAntiAirLeadCompare();

	// ---------------- Aircraft death ----------------
	void StartAircraftDeath();
	void TickAircraftDeath();
	bool SpawnDeathAircraft(FAircraftDeathUnderTest& Entry);
	bool SpawnAirbaseForDeathAircraft(FAircraftDeathUnderTest& Entry, const FVector& Ground);
	void TickDeathWaitingForAirbase(FAircraftDeathUnderTest& Entry);
	/** @return Whether the aircraft was spawned and parked in a bay of the entry's unpacked airbase. */
	bool ParkDeathAircraftInAirbase(FAircraftDeathUnderTest& Entry);
	void CheckNoSmokeLingers(const FAircraftDeathUnderTest& Entry);
	void CheckPiecesCameDown(const FAircraftDeathUnderTest& Entry);
	void LogSunkPieces(const FAircraftDeathUnderTest& Entry) const;
	void CheckParkedPieces(FAircraftDeathUnderTest& Entry);
	void CheckPiecesStayInTheBay(const FAircraftDeathUnderTest& Entry);
	void LogStaticHitsUnder(const FVector2D& Location2D) const;
	/** @return World locations of the wreck's pieces that have geometry; empty without a wreck. */
	/** @return World centre of every wreck piece; OutTransformIndices/OutExtents (optional) tell which piece each is. */
	TArray<FVector> GetWreckPieceLocations(const FAircraftDeathUnderTest& Entry, TArray<int32>* OutTransformIndices = nullptr,
	                                       TArray<FVector>* OutExtents = nullptr) const;
	void TickDeathFlying(FAircraftDeathUnderTest& Entry);
	void KillDeathAircraft(FAircraftDeathUnderTest& Entry);
	void TickDeathFalling(FAircraftDeathUnderTest& Entry);
	void TickDeathWaitingForCleanup(FAircraftDeathUnderTest& Entry);
	void CheckRightAfterKill(FAircraftDeathUnderTest& Entry);
	void CheckImpact(FAircraftDeathUnderTest& Entry);
	void CaptureDeathMoment(FAircraftDeathUnderTest& Entry, const FVector& Focus);
	void EnterDeathStep(FAircraftDeathUnderTest& Entry, EAircraftDeathTestStep NewStep);
	void ApplyDeathEffectOverrides(AAircraftMaster& Aircraft) const;
	void LogWreck(const FAircraftDeathUnderTest& Entry) const;
	void LogNiagaraUserParameters(const class UNiagaraSystem* System) const;

	// ---------------- Vertical take-off (AircraftVtoTest.cpp) ----------------
	void StartAircraftVto();
	void TickAircraftVto();
	void TickVtoSettling(FAircraftVtoUnderTest& Entry);
	void TickVtoTakingOff(FAircraftVtoUnderTest& Entry);
	void TickVtoFiring(FAircraftVtoUnderTest& Entry);
	/** Rig, anim instance and weapon of the parked aircraft, before it takes off. */
	void CheckVtoLoadout(const FAircraftVtoUnderTest& Entry);
	void EnterVtoStep(FAircraftVtoUnderTest& Entry, EAircraftVtoTestStep NewStep);

	// ---------------- Take-off from an airbase (AircraftBaseTakeOffTest.cpp) ----------------
	UPROPERTY()
	FAircraftBaseTakeOffUnderTest M_BaseTakeOff;

	void StartAircraftBaseTakeOff();
	void TickAircraftBaseTakeOff();
	void TickBaseTakeOffWaitingForAirbase(FAircraftBaseTakeOffUnderTest& Entry);
	void TickBaseTakeOffSettling(FAircraftBaseTakeOffUnderTest& Entry);
	/**
	 * @brief Waits for the vertical take-off out of the bay and checks it ends exactly at the take-off height.
	 * @param Entry The aircraft under test.
	 * @param Label Prefix of the check names, one per take-off.
	 * @param NextStep Step once airborne.
	 */
	void TickBaseTakeOffTakingOff(FAircraftBaseTakeOffUnderTest& Entry, const FString& Label,
	                              EAircraftBaseTakeOffStep NextStep);
	void TickBaseTakeOffFlyingOut(FAircraftBaseTakeOffUnderTest& Entry);
	void TickBaseTakeOffReturning(FAircraftBaseTakeOffUnderTest& Entry);
	/** @return Whether a move order away from the airbase was accepted; a parked aircraft takes off for it. */
	bool OrderBaseTakeOffMoveOut(FAircraftBaseTakeOffUnderTest& Entry, const FString& Label);
	/** @return Height of the aircraft above the landscape below it; -1 when no landscape is below. */
	float GetHeightAboveLandscape(const AAircraftMaster& Aircraft) const;
	void EnterBaseTakeOffStep(FAircraftBaseTakeOffUnderTest& Entry, EAircraftBaseTakeOffStep NewStep);

	// ---------------- Terrain following over relief (AircraftTerrainFollowFlightTest.cpp) ----------------
	UPROPERTY()
	FAircraftTerrainFollowFlightUnderTest M_TerrainFlight;

	void StartAircraftTerrainFollow();
	void TickAircraftTerrainFollow();
	/**
	 * @brief Picks the straight route from the anchor with the largest ground height range, so the flight crosses
	 * the strongest relief the map has nearby.
	 * @param Entry Receives route start, end and its lowest / highest ground.
	 * @return Whether a route over landscape was found.
	 */
	bool FindBumpiestRoute(FAircraftTerrainFollowFlightUnderTest& Entry) const;
	/** @return Landscape height at the XY; false where no landscape is. */
	bool GetLandscapeZ(const FVector2D& Location2D, float& OutGroundZ) const;
	void TickTerrainFollowSettling(FAircraftTerrainFollowFlightUnderTest& Entry);
	void TickTerrainFollowFlyingRoute(FAircraftTerrainFollowFlightUnderTest& Entry);
	void TickTerrainFollowAttackDiving(FAircraftTerrainFollowFlightUnderTest& Entry);
	/** @brief Updates the extremes and vertical rate, and logs a sample row now and then. */
	void RecordTerrainFollowSample(FAircraftTerrainFollowFlightUnderTest& Entry, const TCHAR* StepName);
	void EnterTerrainFollowStep(FAircraftTerrainFollowFlightUnderTest& Entry, EAircraftTerrainFollowTestStep NewStep);

	// ---------------- Flight smoothness (AircraftFlightSmoothnessTest.cpp) ----------------
	UPROPERTY()
	FAircraftFlightUnderTest M_Flight;

	void StartAircraftFlight();
	void TickAircraftFlight();
	void TickFlightSettling(FAircraftFlightUnderTest& Entry);
	/** @brief Orders a move whose target lies at the given yaw offset from the aircraft's flight direction. */
	void OrderFlightTurn(FAircraftFlightUnderTest& Entry, float YawOffsetDeg, float Distance,
	                     EAircraftFlightTestStep NextStep);
	void TickFlightTurning(FAircraftFlightUnderTest& Entry);
	void TickFlightAttacking(FAircraftFlightUnderTest& Entry);
	void TickFlightIdle(FAircraftFlightUnderTest& Entry);
	void TickFlightReacquiring(FAircraftFlightUnderTest& Entry);
	/** @brief Spawns an enemy ahead that drives across the aircraft's path, and orders the attack on it. */
	void StartFlightMovingTargetAttack(FAircraftFlightUnderTest& Entry);
	/** @return An enemy armoured car spawned on the ground at the yaw offset and distance from the aircraft. */
	AActor* SpawnFlightTarget(const FAircraftFlightUnderTest& Entry, float YawOffsetDeg, float Distance);
	/** @brief Measures this frame into the current step's metrics and adds a CSV row. */
	void RecordFlightSample(FAircraftFlightUnderTest& Entry);
	void EnterFlightStep(FAircraftFlightUnderTest& Entry, EAircraftFlightTestStep NewStep);
	/** @brief Logs every step's metrics, checks them and writes the CSV. */
	void FinishAircraftFlight(FAircraftFlightUnderTest& Entry);

	// ---------------- Strafing global ability (AircraftStrafeTest.cpp) ----------------
	void StartAircraftStrafe();
	void TickAircraftStrafe();
	/** @return Whether any strafing aircraft has fired since it was first seen. */
	bool TrackStrafeAircraft();
	// Logs the measured MG rounds (FAircraftStrafeShotRecorder), checks them for the strafe gun and writes the CSV.
	void FinishAircraftStrafeQA();
	// Burst counts of the strafe gun audio, then the 20 mm cannon audio set-up on a spawned Me 410.
	void CheckStrafeGunAudio();
	// Spawns every aircraft Blueprint once and checks each strafe MG and 15-25 mm cannon got its gun sounds.
	void CheckGunAudioOfEveryAircraft();
	// Views the target from an oblique camera and takes screenshots at fixed times after the first round.
	void TickStrafeScreenshots(const float SecondsSinceFirstShot);
	// Places the QA camera (made once) to look at LookAt from behind and above, and makes it the view.
	void PointStrafeCamera(const FVector& LookAt);
	// Draws two walking strafe bands (7.92 mm and 20 mm) in front of the camera and screenshots them.
	void TickStrafeImpactShowcase(const float SecondsSincePhaseStart, const float DeltaSeconds);
	// Puts enemy armoured cars on the strafe line, broadside, between the target and 30 m past it.
	void PlaceStrafeTargets(const FVector& ApproachingAircraftLocation);
	void SpawnStrafeTargetSquad(const FTransform& Transform);
	// Suppression (AircraftStrafeTest.cpp), with -AircraftStrafeTargets=Infantry.
	void SpawnSuppressionProbeSquad();
	void TickSuppressionProbe();
	void SuppressionProbe_StartWalking(ASquadController& Squad);
	void SuppressionProbe_Suppress(ASquadController& Squad);
	void SuppressionProbe_TickSuppressed(ASquadController& Squad, float StepSeconds);
	void SuppressionProbe_CheckWhileSuppressed(ASquadController& Squad);
	void SuppressionProbe_CheckReleased(ASquadController& Squad);
	void SuppressionProbe_CheckResumedOrder(ASquadController& Squad);
	void SuppressionProbe_EnterStep(ESquadSuppressionProbeStep NewStep);
	void SampleStrafeSuppression();
	void SampleSuppressedSoldier(ASquadUnit& Soldier);
	void CheckStrafeSuppression();
	// Squads spawn their soldiers after BeginPlay: records each soldier and its health as a target once they are there.
	void RecordStrafeTargetSoldiers();
	// Total health the strafe targets lost (destroyed ones count their whole start health).
	float GetStrafeTargetDamage(int32& OutDestroyed) const;

	// ---------------- One run, one dead T-34 (HortenTankKillTest.cpp) ----------------
	void StartHortenTankKill();
	void TickHortenTankKill();
	void HortenTankKill_StartTrial();
	void HortenTankKill_OrderAttack();
	void HortenTankKill_FinishTrial();
	void HortenTankKill_Capture();

	// ---------------- A pair of Il-2s against one tank (Il2AttackRunTest.cpp) ----------------
	void StartIl2AttackRun();
	void TickIl2AttackRun();
	void Il2AttackRun_StartTrial();
	void Il2AttackRun_OrderAttack();
	void Il2AttackRun_FinishTrial();
	void Il2AttackRun_Capture();

	// ---------------- Drop plane VTOL engines (AircraftVtolEnginesTest.cpp) ----------------
	void StartAircraftVtolEngines();
	void StartNextVtolPlane();
	void TickAircraftVtolEngines();
	void TickVtolCruiseSample(FAircraftVtolEnginesUnderTest& Entry, float Waited);
	void TickVtolLandedSample(FAircraftVtolEnginesUnderTest& Entry, EAircraftLandingState State);
	void FinishVtolPlane(FAircraftVtolEnginesUnderTest& Entry);
	void TickVtolParked(FAircraftVtolEnginesUnderTest& Entry, float Waited);
	void CheckVtolEnginesClearance(const FAircraftVtolEnginesUnderTest& Entry);
	void CaptureVtolMoment(const FAircraftVtolEnginesUnderTest& Entry, const FString& Moment);

	// ---------------- Vehicle drop global abilities (AircraftDropTest.cpp) ----------------
	void StartAircraftDrop();
	void TickAircraftDrop();
};
