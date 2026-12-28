// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "RunningGearTestSubsystem.generated.h"

class ACPPController;
class ACameraActor;
class ATrackedTankMaster;

enum class ERunningGearTestStep : uint8
{
	WaitingForGame,
	Spawning,
	Settling,
	// -RGDeploy: trucks become buildings and trucks again before they drive.
	Deploying,
	PackingUp,
	Driving,
	Finished
};

enum class ERunningGearTestMode : uint8
{
	// Only spawns the tanks; -VehicleAvoidanceMeasure -VehicleAvoidanceDrive then gives the orders.
	Spawn,
	// Every tank drives its own lane out and back; measures how well it follows its path.
	Course,
	// All tanks drive in one mass; measures frame times.
	Perf,
	// Every tank stands on uneven ground and has its picture taken from the side and from the front.
	Gallery
};

/** A wheel's measurements across both legs, retained when the path following counters reset. */
struct FRunningGearTestWheel
{
	FName Bone;
	int32 BoneIndex = INDEX_NONE;
	double Radius = 0.0;
	FVector2D OffsetFromPivot = FVector2D::ZeroVector;
	bool bSteered = false;
	double LastHeight = 0.0;
	float LastSteer = 0.f;
	double LastRolled = 0.0;
	double MaxHeightStep = 0.0;
	double MaxSteerStep = 0.0;
	double StraightDriven = 0.0;
	double StraightRolled = 0.0;
	int32 CurveDirection = 0;
	int32 CurveFrames = 0;
	int32 CurveSamples = 0;
	int32 WrongCurveSamples = 0;
};

struct FRunningGearWheelCourse
{
	TArray<FRunningGearTestWheel> Wheels;
	TArray<float> Gaps;
	FTransform LastChassisPose;
	double PivotX = 0.0;
	int32 MissedGround = 0;
	int32 MissedPoses = 0;
	int32 PosePairs = 0;
	int32 SteerPairs = 0;
	int32 MissedStates = 0;
	int32 WrongTimeSteps = 0;
	int32 MissingBones = 0;
	bool bWheeled = false;
	bool bSprung = false;
	bool bHasPreviousPose = false;
	bool bHasPreviousStates = false;
};

/** One tank of the test and what it did on the leg it drives now. */
struct FRunningGearTestTank
{
	TWeakObjectPtr<ATrackedTankMaster> Tank;
	int32 ClassIndex = 0;
	FVector Home = FVector::ZeroVector;
	FVector Goal = FVector::ZeroVector;
	float GoalYaw = 0.f;

	TArray<FVector2D> Path;
	FVector LastLocation = FVector::ZeroVector;
	FVector LastVelocity = FVector::ZeroVector;
	FVector LastUp = FVector::UpVector;
	float ArrivalSeconds = -1.f;
	double DistanceDriven = 0.0;
	double PathErrorSum = 0.0;
	double WorstPathError = 0.0;
	double VerticalJoltSquaredSum = 0.0;
	double TiltRateSquaredSum = 0.0;
	double SteepestTilt = 0.0;
	int32 NumSamples = 0;
	int32 NumPathSamples = 0;
	// Part of the weight on the springs, and the height of the hull over the ground under its middle.
	double CarriedShareSum = 0.0;
	double RideHeightSum = 0.0;
	// The same on the hard deck of -RGDeck, with the lowest height of the hull over it.
	double DeckCarriedShareSum = 0.0;
	double DeckHeightSum = 0.0;
	double LowestDeckHeight = MAX_dbl;
	int32 NumDeckSamples = 0;
	FRunningGearWheelCourse WheelCourse;
};

/** Frame times of one measured stretch, in milliseconds. */
struct FRunningGearFrameTimes
{
	TArray<float> Frame;
	double GameThread = 0.0;
	double RenderThread = 0.0;
	double RhiThread = 0.0;
	double Gpu = 0.0;
	double MovingTanks = 0.0;
	double TanksInView = 0.0;
	int32 NumCounts = 0;
};

/**
 * @brief Compares ground vehicles on any map: -RunningGearTest -RGMode=spawn|course|perf|gallery
 * -RGUnit=/Game/Path/BP.BP_C[+/Game/Path/Other.Other_C] -RGCount=N [-RGAt=X,Y] [-RGShots] [-RGStatDump] [-RGTurns].
 * Logs RTS_RUNNING_GEAR lines and quits, except in spawn mode. Not part of a shipping build.
 */
UCLASS()
class URunningGearTestSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	// The game boots paused behind the start widget; the test has to tick to start it.
	virtual bool IsTickableWhenPaused() const override { return true; }

private:
	ERunningGearTestStep M_Step = ERunningGearTestStep::WaitingForGame;
	ERunningGearTestMode M_Mode = ERunningGearTestMode::Course;
	TWeakObjectPtr<ACPPController> M_PlayerController;
	TWeakObjectPtr<ACameraActor> M_Camera;

	UPROPERTY()
	TArray<TObjectPtr<UClass>> M_TankClasses;

	TArray<FRunningGearTestTank> M_Tanks;
	FVector2D M_Middle = FVector2D::ZeroVector;
	int32 M_NumTanks = 1;
	int32 M_NumTanksPerRow = 1;
	int32 M_NumSpawned = 0;
	int32 M_LegIndex = 0;
	float M_StepStartSeconds = 0.f;
	float M_NextShotSeconds = 0.f;
	int32 M_NumShots = 0;
	double M_StartRealSeconds = 0.0;
	double M_LastFrameRealSeconds = 0.0;
	bool bM_TakesShots = false;
	FString M_ShotName = TEXT("course");
	FString M_WheelVideoDir;
	int32 M_WheelVideoFrames = 0;
	float M_LegacyWheelRadius = 0.f;
	TArray<FString> M_LegacyWheelBones;
	bool bM_DumpsStats = false;
	bool bM_WatchesTurns = false;
	// A bridge of plain boxes over the middle of the course: ground that is not landscape.
	bool bM_HasDeck = false;
	bool bM_DeploysTrucks = false;
	// -RGStack: pairs of tanks put down in each other, of which the lower one drives off; -RGTip: tanks put down on their side.
	bool bM_Stacks = false;
	bool bM_Tips = false;
	float M_StackSeconds = 0.f;
	TArray<FVector4> M_StackWorst;
	TArray<FQuat> M_StackLast;
	void WatchStacks(UWorld& World, float DeltaTime);
	float M_PackedUpSeconds = -1.f;
	double M_DeckTop = 0.0;
	float M_NextTurnWatchSeconds = 0.f;
	bool bM_IsMeasuring = false;
	bool bM_IsSuppressingErrorDialogs = false;
	FRunningGearFrameTimes M_FrameTimes;

	void ReadCommandLine();
	void TickWaitingForGame(UWorld& World);
	void TickSpawning(UWorld& World);
	/** Takes away the tanks that stand on the test map to be driven by hand. */
	void RemoveShowTanks(UWorld& World) const;
	void SpawnTank(UWorld& World, int32 TankIndex);
	void EnterStep(ERunningGearTestStep NewStep);
	float GetSecondsInStep() const;

	void StartLeg();
	void OrderTank(FRunningGearTestTank& TestTank, int32 TankIndex);
	void TickCourse(float DeltaTime);
	void SampleTank(FRunningGearTestTank& TestTank, float DeltaTime);
	void SamplePath(FRunningGearTestTank& TestTank) const;
	void SampleRide(FRunningGearTestTank& TestTank) const;
	void ReportCourseLeg() const;
	void InitWheelCourse(FRunningGearTestTank& TestTank) const;
	/** @brief Keeps the chassis bones evaluating even if the course game has no renderer. */
	void KeepWheelPoseTicking(FRunningGearTestTank& TestTank) const;
	/**
	 * @brief Reads the pose after the mesh ticks so the comparison uses the drawn tyres.
	 * @param TestTank Vehicle with its previous course location and pose measurements.
	 * @param bIsMoving Whether the chassis is driving fast enough to sample tyre clearance.
	 * @param DeltaTime Simulation step for the pose pair.
	 */
	void SampleWheelCourse(FRunningGearTestTank& TestTank, bool bIsMoving, float DeltaTime) const;
	void ReportWheelCourse() const;

	/** Logs every tank that turns on the spot while it follows a path: the point it wants, and why it is not there. */
	void WatchTurns();
	void WatchTurn(const ATrackedTankMaster& Tank) const;

	/** Logs what every tank is made of and how it stands. */
	void ReportStanding() const;
	void LiftFogOfWar(const UWorld& World) const;
	void BuildDeck(UWorld& World);
	void OrderDeploy() const;
	void TickDeploying();
	/** -RGFolds: how far the parts of a deploying truck have folded down, per second. */
	void WatchFolds() const;
	void TickPackingUp();
	void TraceDrive() const;
	void TickGallery();

	void TickPerf();
	void CountTanks();
	void ReportPerfLeg() const;
	/** @return Smallest/middle/largest height of the tanks in view, as a part of the height of the screen. */
	FString GetScreenSizes() const;

	void UpdateCamera(UWorld& World);
	void TakeWheelVideoFrame();
	void TakeShot(const UWorld& World);
	void FinishLeg();
};
