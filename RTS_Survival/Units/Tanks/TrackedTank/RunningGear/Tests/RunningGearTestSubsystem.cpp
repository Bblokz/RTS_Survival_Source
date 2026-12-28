// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RunningGearTestSubsystem.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "Algo/Count.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/PostProcessComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "NavigationPath.h"
#include "RenderTimer.h"
#include "RHI.h"
#include "RHIStats.h"
#include "RTS_Survival/FOWSystem/FowComponent/FowComp.h"
#include "RTS_Survival/FOWSystem/FowManager/FowManager.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/GrenadeComponent/Tests/GrenadeTestHelpers.h"
#include "RTS_Survival/RTSComponents/RTSOptimizer/RTSOptimizer.h"
#include "RTS_Survival/Units/Tanks/AITankMaster.h"
#include "RTS_Survival/Units/Tanks/TrackedTank/PathFollowingComponent/TrackPathFollowingComponent.h"
#include "RTS_Survival/Units/Tanks/TrackedTank/RunningGear/SprungWheelAnimInstance.h"
#include "RTS_Survival/Units/Tanks/TrackedTank/RunningGear/TrackRunningGearData.h"
#include "RTS_Survival/Units/Tanks/TrackedTank/RunningGear/TrackSuspensionComponent.h"
#include "RTS_Survival/Units/Tanks/TrackedTank/TrackedTankMaster.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "UnrealClient.h"

#endif

DEFINE_LOG_CATEGORY_STATIC(LogRTSRunningGear, Log, All);

namespace RunningGearTestPrivate
{
	const TCHAR* const TestSwitch = TEXT("RunningGearTest");
	const FName ShowTankTag = TEXT("RunningGearShow");

	constexpr double HudBuildSeconds = 6.0;
	constexpr double MaxRunRealSeconds = 5400.0;
	constexpr int32 TanksSpawnedPerFrame = 8;
	constexpr float SettleSeconds = 8.f;
	constexpr float SpawnHeight = 40.f;
	constexpr float GroundTraceHalfHeight = 20000.f;

	// Course: lanes far enough apart that no tank meets another.
	constexpr float CourseLaneSpacing = 2500.f;
	constexpr float CourseLength = 30000.f;
	// The deck of -RGDeck: a flat top with a ramp of about nine degrees at both ends.
	constexpr float DeckHalfLength = 2500.f;
	constexpr float DeckHeight = 150.f;
	constexpr float DeckRampLength = 1000.f;
	constexpr float DeckThickness = 100.f;
	constexpr float CourseMaxSeconds = 150.f;
	constexpr int32 CourseLegs = 2;
	constexpr float CourseFinalYaw = 90.f;

	// Perf: one mass of tanks; every four lanes trade places on the way, so the avoidance has work too.
	constexpr int32 PerfTanksPerRow = 32;
	constexpr float PerfLaneSpacing = 1000.f;
	constexpr float PerfRowSpacing = 1200.f;
	constexpr float PerfDriveDistance = 32000.f;
	constexpr int32 PerfCrossingLanes = 4;
	constexpr float PerfWarmUpSeconds = 10.f;
	constexpr float PerfMeasureSeconds = 25.f;
	// Out with all tanks in view, back again seen like a player sees a battle.
	constexpr int32 PerfLegs = 2;
	constexpr int32 FramesBetweenCounts = 30;
	constexpr int32 StatDumpFrames = 600;

	constexpr float OverviewHeight = 30000.f;
	constexpr float OverviewBack = 26000.f;
	constexpr float BattleViewHeight = 2800.f;
	constexpr float BattleViewBack = 1100.f;
	constexpr float CloseViewSide = 560.f;
	constexpr float CloseViewHeight = 95.f;
	constexpr float SecondsBetweenShots = 0.5f;

	// Gallery: every tank gets some pictures, each from another side.
	constexpr int32 ShotsPerTank = 2;
	constexpr int32 GalleryTanksPerRow = 8;
	constexpr float SecondsPerGalleryShot = 0.7f;
	constexpr float GalleryAimSeconds = 0.5f;
	// The camera needs a moment to come from where the game had it.
	constexpr int32 GalleryWarmUpShots = 6;

	constexpr float MovingSpeed = 50.f;
	constexpr float SecondsBetweenTurnWatches = 0.5f;
	constexpr double MillisecondsPerSecond = 1000.0;

	float GetPercentile(const TArray<float>& SortedValues, const float Percentile)
	{
		if (SortedValues.IsEmpty())
		{
			return 0.f;
		}
		return SortedValues[FMath::Clamp(
			FMath::FloorToInt(Percentile * (SortedValues.Num() - 1)), 0, SortedValues.Num() - 1)];
	}

	double GetDistanceToPath(const TArray<FVector2D>& Path, const FVector2D& Location)
	{
		double SmallestDistance = MAX_dbl;
		for (int32 PointIndex = 1; PointIndex < Path.Num(); ++PointIndex)
		{
			SmallestDistance = FMath::Min(SmallestDistance, FVector2D::Distance(
				Location,
				FMath::ClosestPointOnSegment2D(Location, Path[PointIndex - 1], Path[PointIndex])));
		}
		return SmallestDistance;
	}
}

bool URunningGearTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
#if RTS_WITH_MAP_TESTS
	const UWorld* const OuterWorld = Cast<UWorld>(Outer);
	return IsValid(OuterWorld) && OuterWorld->IsGameWorld()
		&& FParse::Param(FCommandLine::Get(), RunningGearTestPrivate::TestSwitch);
#else
	return false;
#endif
}

TStatId URunningGearTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(URunningGearTestSubsystem, STATGROUP_Tickables);
}

#if RTS_WITH_MAP_TESTS

namespace RunningGearTestPrivate
{
	constexpr float WheelFrameSeconds = 1.f / 30.f;
	constexpr float WheelFrameTolerance = 0.0001f;
	constexpr int32 WheelVideoFrames = 360;
	constexpr float WheelVideoStartSeconds = 3.f;
	constexpr double TyreGapLimit = 6.0;

	void AddCourseWheel(FRunningGearWheelCourse& Course, const USkeletalMeshComponent& Mesh, const FName Bone,
	                    const double Radius, const bool bSteered)
	{
		const int32 BoneIndex = Mesh.GetBoneIndex(Bone);
		if (BoneIndex == INDEX_NONE || Radius <= 0.0)
		{
			++Course.MissingBones;
			return;
		}
		if (Course.Wheels.ContainsByPredicate([Bone](const FRunningGearTestWheel& Wheel) { return Wheel.Bone == Bone; }))
		{
			return;
		}
		FRunningGearTestWheel& Wheel = Course.Wheels.AddDefaulted_GetRef();
		Wheel.Bone = Bone;
		Wheel.BoneIndex = BoneIndex;
		Wheel.Radius = Radius;
		Wheel.bSteered = bSteered;
	}

	void SetUpSprungCourseWheels(FRunningGearWheelCourse& Course, const USkeletalMeshComponent& Mesh,
	                            const USkeletalMesh& Asset, const FTrackRunningGearLayout& Layout)
	{
		double FrontAxle = -MAX_dbl;
		double RearAxle = MAX_dbl;
		double RoadAxleSum = 0.0;
		int32 NumRoadAxles = 0;
		for (const FTrackAxle& Axle : Layout.Axles)
		{
			AddCourseWheel(Course, Mesh, Axle.LeftBone, Axle.Radius, Axle.Role == ETrackAxleRole::Steered);
			AddCourseWheel(Course, Mesh, Axle.RightBone, Axle.Radius, Axle.Role == ETrackAxleRole::Steered);
			if (Mesh.GetBoneIndex(Axle.LeftBone) == INDEX_NONE || Mesh.GetBoneIndex(Axle.RightBone) == INDEX_NONE)
			{
				continue;
			}
			const double LeftX = Asset.GetComposedRefPoseMatrix(Axle.LeftBone).GetOrigin().X;
			const double RightX = Asset.GetComposedRefPoseMatrix(Axle.RightBone).GetOrigin().X;
			const double AxleX = (LeftX + RightX) * 0.5;
			FrontAxle = FMath::Max(FrontAxle, AxleX);
			RearAxle = FMath::Min(RearAxle, AxleX);
			if (Axle.Role == ETrackAxleRole::Road)
			{
				RoadAxleSum += AxleX;
				++NumRoadAxles;
			}
		}
		if (FrontAxle < RearAxle)
		{
			return;
		}
		Course.PivotX = NumRoadAxles > 0 ? RoadAxleSum / NumRoadAxles : (FrontAxle + RearAxle) * 0.5;
		for (FRunningGearTestWheel& Wheel : Course.Wheels)
		{
			const FVector Rest = Asset.GetComposedRefPoseMatrix(Wheel.Bone).GetOrigin();
			Wheel.OffsetFromPivot = FVector2D(Rest.X - Course.PivotX, Rest.Y);
		}
	}

	void SampleTyreGap(const UWorld& World, FRunningGearWheelCourse& Course, const FVector& Centre, const double Radius)
	{
		constexpr double WheelTraceHalfLength = 400.0;
		const FVector Vertical = FVector::UpVector * WheelTraceHalfLength;
		FHitResult Ground;
		if (World.LineTraceSingleByChannel(Ground, Centre + Vertical, Centre - Vertical, COLLISION_TRACE_LANDSCAPE))
		{
			// Find the local normal with a vertical ray, then measure from the wheel centre on that axis.
			const FVector Normal = Ground.ImpactNormal;
			const FVector Offset = Normal * WheelTraceHalfLength;
			if (World.LineTraceSingleByChannel(Ground, Centre + Offset, Centre - Offset, COLLISION_TRACE_LANDSCAPE))
			{
				const double Gap = FVector::DotProduct(Centre - Ground.ImpactPoint, Normal) - Radius;
				Course.Gaps.Add(static_cast<float>(FMath::Abs(Gap)));
				return;
			}
		}
		++Course.MissedGround;
	}

	struct FWheelCourseTravel
	{
		double Forward = 0.0;
		double Yaw = 0.0;
		double Scale = 1.0;
		bool bStraight = false;
		bool bDriving = false;
	};

	FWheelCourseTravel GetWheelCourseTravel(const FRunningGearWheelCourse& Course, const FTransform& Chassis,
	                                       const bool bIsMoving)
	{
		constexpr double StraightYawDegrees = 0.1;
		constexpr double StraightHeadingDegrees = 3.0;
		const FVector Pivot(Course.PivotX, 0.0, 0.0);
		const FVector Travel = Chassis.TransformPosition(Pivot) - Course.LastChassisPose.TransformPosition(Pivot);
		const FVector LocalTravel = Course.LastChassisPose.InverseTransformVectorNoScale(Travel);
		const double Yaw = FMath::FindDeltaAngleDegrees(Course.LastChassisPose.Rotator().Yaw, Chassis.Rotator().Yaw);
		const bool bStraight = bIsMoving && LocalTravel.X > 0.0 && FMath::Abs(Yaw) <= StraightYawDegrees
			&& FMath::Abs(FMath::RadiansToDegrees(FMath::Atan2(LocalTravel.Y, LocalTravel.X))) <= StraightHeadingDegrees;
		return {LocalTravel.X, FMath::DegreesToRadians(Yaw), FMath::Abs(Chassis.GetScale3D().X), bStraight, bIsMoving};
	}

	void SampleCurve(FRunningGearTestWheel& Wheel, const FWheelCourseTravel& Travel, const float Steer)
	{
		constexpr double CurveSteerDegrees = 3.0;
		constexpr int32 CurveFramesToSettle = 10;
		const double DirectionOfTravel = FMath::Sign(Travel.Forward);
		const double LateralMotion = Travel.Yaw * Wheel.OffsetFromPivot.X * Travel.Scale;
		const double LongitudinalMotion =
			FMath::Abs(Travel.Forward) - DirectionOfTravel * Travel.Yaw * Wheel.OffsetFromPivot.Y * Travel.Scale;
		const double ExpectedAngle = DirectionOfTravel *
			FMath::Atan2(LateralMotion, FMath::Max(LongitudinalMotion, UE_DOUBLE_SMALL_NUMBER));
		if (not Travel.bDriving || FMath::Abs(FMath::RadiansToDegrees(ExpectedAngle)) < CurveSteerDegrees)
		{
			Wheel.CurveFrames = 0;
			return;
		}
		const int32 Direction = ExpectedAngle > 0.0 ? 1 : -1;
		Wheel.CurveFrames = Direction == Wheel.CurveDirection ? Wheel.CurveFrames + 1 : 1;
		Wheel.CurveDirection = Direction;
		if (Wheel.CurveFrames >= CurveFramesToSettle)
		{
			++Wheel.CurveSamples;
			Wheel.WrongCurveSamples += Steer * Direction <= 0.f ? 1 : 0;
		}
	}

	void SampleSprungWheel(FRunningGearTestWheel& Wheel, const FSprungWheelState& State,
	                       const FWheelCourseTravel& Travel, const bool bHasPreviousState)
	{
		if (bHasPreviousState && Travel.bStraight)
		{
			Wheel.StraightDriven += Travel.Forward;
			Wheel.StraightRolled += (State.RolledDistance - Wheel.LastRolled) * Travel.Scale;
		}
		if (Wheel.bSteered && bHasPreviousState)
		{
			const double Step = FMath::RadiansToDegrees(FMath::Abs(
				FMath::FindDeltaAngleRadians(static_cast<double>(Wheel.LastSteer), static_cast<double>(State.SteerAngle))));
			Wheel.MaxSteerStep = FMath::Max(Wheel.MaxSteerStep, Step);
			SampleCurve(Wheel, Travel, State.SteerAngle);
		}
		Wheel.LastSteer = State.SteerAngle;
		Wheel.LastRolled = State.RolledDistance;
	}

	bool HasFreshWheelPose(const USkeletalMeshComponent* Mesh, const FRunningGearWheelCourse& Course)
	{
		return IsValid(Mesh) && Mesh->PoseTickedThisFrame() &&
			Mesh->GetCurrentBoneTransformFrame() == static_cast<uint32>(GFrameCounter) &&
			not Course.Wheels.ContainsByPredicate([Mesh](const FRunningGearTestWheel& Wheel)
			{
				return not Mesh->GetComponentSpaceTransforms().IsValidIndex(Wheel.BoneIndex);
			});
	}

	const FSprungWheelState* FindWheelState(const TArray<FSprungWheelState>& States, const FName Bone)
	{
		return States.FindByPredicate([Bone](const FSprungWheelState& State) { return State.Bone == Bone; });
	}

	bool HasWheelStates(const TArray<FSprungWheelState>& States, const FRunningGearWheelCourse& Course)
	{
		return Course.bSprung && States.Num() == Course.Wheels.Num() &&
			not Course.Wheels.ContainsByPredicate([&States](const FRunningGearTestWheel& Wheel)
			{
				const FSprungWheelState* const State = FindWheelState(States, Wheel.Bone);
				return not State || not FMath::IsFinite(State->SteerAngle) || not FMath::IsFinite(State->RolledDistance);
			});
	}
}

void URunningGearTestSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	// An error dialog would stall the run; the errors still reach the log.
	RTSFunctionLibrary::PushModalDialogSuppression();
	bM_IsSuppressingErrorDialogs = true;
	M_StartRealSeconds = FPlatformTime::Seconds();
	ReadCommandLine();
	// Before anything else counts the tanks on the map.
	RemoveShowTanks(InWorld);
}

void URunningGearTestSubsystem::Deinitialize()
{
	if (bM_IsSuppressingErrorDialogs)
	{
		RTSFunctionLibrary::PopModalDialogSuppression();
		bM_IsSuppressingErrorDialogs = false;
	}
	Super::Deinitialize();
}

void URunningGearTestSubsystem::ReadCommandLine()
{
	const TCHAR* const CommandLine = FCommandLine::Get();
	FString ModeText;
	FParse::Value(CommandLine, TEXT("RGMode="), ModeText);
	if (ModeText == TEXT("perf"))
	{
		M_Mode = ERunningGearTestMode::Perf;
	}
	if (ModeText == TEXT("spawn"))
	{
		M_Mode = ERunningGearTestMode::Spawn;
	}
	if (ModeText == TEXT("gallery"))
	{
		M_Mode = ERunningGearTestMode::Gallery;
	}
	FParse::Value(CommandLine, TEXT("RGShotName="), M_ShotName);
	if (M_Mode == ERunningGearTestMode::Course)
	{
		FParse::Value(CommandLine, TEXT("RGWheelVideoDir="), M_WheelVideoDir);
		FParse::Value(CommandLine, TEXT("RGWheelRadius="), M_LegacyWheelRadius);
		FString LegacyBones;
		if (FParse::Value(CommandLine, TEXT("RGWheelBones="), LegacyBones))
		{
			LegacyBones.ParseIntoArray(M_LegacyWheelBones, TEXT("+"));
		}
	}
	FParse::Value(CommandLine, TEXT("RGCount="), M_NumTanks);
	bM_TakesShots = FParse::Param(CommandLine, TEXT("RGShots"));
	bM_DumpsStats = FParse::Param(CommandLine, TEXT("RGStatDump"));
	bM_WatchesTurns = FParse::Param(CommandLine, TEXT("RGTurns"));
	bM_HasDeck = FParse::Param(CommandLine, TEXT("RGDeck"));
	bM_DeploysTrucks = FParse::Param(CommandLine, TEXT("RGDeploy"));
	bM_Tips = FParse::Param(CommandLine, TEXT("RGTip"));
	bM_Stacks = bM_Tips || FParse::Param(CommandLine, TEXT("RGStack"));
	M_NumTanksPerRow = RunningGearTestPrivate::PerfTanksPerRow;
	if (M_Mode == ERunningGearTestMode::Course)
	{
		M_NumTanksPerRow = M_NumTanks;
	}
	if (M_Mode == ERunningGearTestMode::Gallery)
	{
		M_NumTanksPerRow = RunningGearTestPrivate::GalleryTanksPerRow;
	}
	if (M_Mode == ERunningGearTestMode::Spawn)
	{
		M_NumTanksPerRow = FMath::CeilToInt(FMath::Sqrt(static_cast<float>(M_NumTanks)));
	}
	FString LocationText;
	FString LocationX;
	FString LocationY;
	if (FParse::Value(CommandLine, TEXT("RGAt="), LocationText, false)
		&& LocationText.Split(TEXT(","), &LocationX, &LocationY))
	{
		M_Middle = FVector2D(FCString::Atof(*LocationX), FCString::Atof(*LocationY));
	}
	FString UnitText;
	FParse::Value(CommandLine, TEXT("RGUnit="), UnitText);
	TArray<FString> UnitPaths;
	UnitText.ParseIntoArray(UnitPaths, TEXT("+"));
	FString UnitListFile;
	if (FParse::Value(CommandLine, TEXT("RGUnitList="), UnitListFile))
	{
		// One class path per line; too many units for the command line.
		FFileHelper::LoadFileToStringArray(UnitPaths, *UnitListFile);
	}
	for (const FString& UnitPath : UnitPaths)
	{
		UClass* const TankClass = LoadClass<ATrackedTankMaster>(nullptr, *UnitPath);
		UE_LOG(LogRTSRunningGear, Display, TEXT("RTS_RUNNING_GEAR unit=%s loaded=%d"), *UnitPath, IsValid(TankClass));
		if (IsValid(TankClass))
		{
			M_TankClasses.Add(TankClass);
		}
	}
}

void URunningGearTestSubsystem::EnterStep(const ERunningGearTestStep NewStep)
{
	M_Step = NewStep;
	M_StepStartSeconds = GetWorld()->GetTimeSeconds();
	M_NextShotSeconds = M_StepStartSeconds;
}

float URunningGearTestSubsystem::GetSecondsInStep() const
{
	return GetWorld()->GetTimeSeconds() - M_StepStartSeconds;
}

void URunningGearTestSubsystem::Tick(const float DeltaTime)
{
	Super::Tick(DeltaTime);
	UWorld* const World = GetWorld();
	if (IsValid(World))
	{
		// Also in spawn mode, where this test is finished as soon as the tanks stand.
		WatchTurns();
		if (bM_Stacks && M_NumSpawned >= M_NumTanks)
		{
			WatchStacks(*World, DeltaTime);
		}
	}
	if (not IsValid(World) || M_Step == ERunningGearTestStep::Finished || not bM_IsSuppressingErrorDialogs)
	{
		return;
	}
	if (FPlatformTime::Seconds() - M_StartRealSeconds > RunningGearTestPrivate::MaxRunRealSeconds)
	{
		UE_LOG(LogRTSRunningGear, Error, TEXT("RTS_RUNNING_GEAR RESULT TIMEOUT"));
		M_Step = ERunningGearTestStep::Finished;
		FPlatformMisc::RequestExit(false, TEXT("RunningGearTest"));
		return;
	}
	if (M_Step == ERunningGearTestStep::WaitingForGame)
	{
		TickWaitingForGame(*World);
		return;
	}
	if (M_PlayerController.IsValid() && M_PlayerController->GetIsGameOnPause())
	{
		FGrenadeTestHelpers::KeepGameRunning(*World, M_PlayerController.Get());
	}
	UpdateCamera(*World);
	if (M_Step == ERunningGearTestStep::Spawning)
	{
		TickSpawning(*World);
		return;
	}
	if (M_Step == ERunningGearTestStep::Settling)
	{
		if (M_Mode == ERunningGearTestMode::Course)
		{
			for (FRunningGearTestTank& TestTank : M_Tanks)
			{
				KeepWheelPoseTicking(TestTank);
			}
		}
		if (GetSecondsInStep() >= RunningGearTestPrivate::SettleSeconds)
		{
			ReportStanding();
			if (M_Mode == ERunningGearTestMode::Gallery)
			{
				LiftFogOfWar(*World);
				EnterStep(ERunningGearTestStep::Driving);
				return;
			}
			if (bM_DeploysTrucks)
			{
				OrderDeploy();
				EnterStep(ERunningGearTestStep::Deploying);
				return;
			}
			if (M_Mode == ERunningGearTestMode::Course)
			{
				// Keep the settled pose as the first frame pair when the move begins.
				for (FRunningGearTestTank& TestTank : M_Tanks)
				{
					if (TestTank.Tank.IsValid())
					{
						SampleWheelCourse(TestTank, false, DeltaTime);
					}
				}
			}
			StartLeg();
		}
		return;
	}
	if (M_Step == ERunningGearTestStep::Deploying)
	{
		TickDeploying();
		return;
	}
	if (M_Step == ERunningGearTestStep::PackingUp)
	{
		TickPackingUp();
		return;
	}
	if (M_Mode == ERunningGearTestMode::Gallery)
	{
		TickGallery();
		return;
	}
	if (bM_DeploysTrucks)
	{
		TraceDrive();
	}
	if (M_Mode == ERunningGearTestMode::Course)
	{
		TickCourse(DeltaTime);
		return;
	}
	TickPerf();
}

void URunningGearTestSubsystem::TickWaitingForGame(UWorld& World)
{
	const bool bIsHudBuilt = FPlatformTime::Seconds() - M_StartRealSeconds > RunningGearTestPrivate::HudBuildSeconds;
	if (not bIsHudBuilt || not FGrenadeTestHelpers::TryStartGame(World, M_PlayerController) || World.IsPaused())
	{
		return;
	}
	if (M_TankClasses.IsEmpty())
	{
		UE_LOG(LogRTSRunningGear, Error, TEXT("RTS_RUNNING_GEAR RESULT NO_UNIT"));
		M_Step = ERunningGearTestStep::Finished;
		FPlatformMisc::RequestExit(false, TEXT("RunningGearTest"));
		return;
	}
	if (bM_HasDeck)
	{
		BuildDeck(World);
	}
	EnterStep(ERunningGearTestStep::Spawning);
}

void URunningGearTestSubsystem::TickSpawning(UWorld& World)
{
	for (int32 Count = 0; Count < RunningGearTestPrivate::TanksSpawnedPerFrame && M_NumSpawned < M_NumTanks; ++Count)
	{
		SpawnTank(World, M_NumSpawned);
		++M_NumSpawned;
	}
	if (M_NumSpawned < M_NumTanks)
	{
		return;
	}
	UE_LOG(LogRTSRunningGear, Display, TEXT("RTS_RUNNING_GEAR spawned=%d of %d"), M_Tanks.Num(), M_NumTanks);
	if (M_Mode == ERunningGearTestMode::Spawn)
	{
		M_Step = ERunningGearTestStep::Finished;
		return;
	}
	EnterStep(ERunningGearTestStep::Settling);
}

void URunningGearTestSubsystem::RemoveShowTanks(UWorld& World) const
{
	TArray<AActor*> ShowTanks;
	UGameplayStatics::GetAllActorsWithTag(&World, RunningGearTestPrivate::ShowTankTag, ShowTanks);
	for (AActor* const ShowTank : ShowTanks)
	{
		if (IsValid(ShowTank))
		{
			ShowTank->Destroy();
		}
	}
	UE_LOG(LogRTSRunningGear, Display, TEXT("RTS_RUNNING_GEAR removed_show_tanks=%d"), ShowTanks.Num());
}

void URunningGearTestSubsystem::BuildDeck(UWorld& World)
{
	using namespace RunningGearTestPrivate;
	const FVector Middle(M_Middle.X, M_Middle.Y, 0.f);
	const FVector TraceOffset(0.f, 0.f, GroundTraceHalfHeight);
	FHitResult Ground;
	UStaticMesh* const Box = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (not IsValid(Box) || not World.LineTraceSingleByChannel(
		Ground, Middle + TraceOffset, Middle - TraceOffset, COLLISION_TRACE_LANDSCAPE))
	{
		UE_LOG(LogRTSRunningGear, Error, TEXT("RTS_RUNNING_GEAR no deck"));
		bM_HasDeck = false;
		return;
	}
	M_DeckTop = Ground.ImpactPoint.Z + DeckHeight;
	const float HalfWidth = (M_NumTanksPerRow + 1) * CourseLaneSpacing * 0.5f;
	const float RampPitch = FMath::RadiansToDegrees(FMath::Atan2(DeckHeight, DeckRampLength));
	const float RampSlope = FMath::Sqrt(FMath::Square(DeckRampLength) + FMath::Square(DeckHeight));
	const auto PlaceBox = [&World, Box, HalfWidth](const FVector& TopCentre, const float Pitch, const float Length)
	{
		const FRotator Rotation(Pitch, 0.f, 0.f);
		AStaticMeshActor* const Part = World.SpawnActor<AStaticMeshActor>(
			TopCentre - Rotation.RotateVector(FVector::UpVector) * DeckThickness * 0.5f, Rotation);
		UStaticMeshComponent* const Mesh = Part->GetStaticMeshComponent();
		Mesh->SetMobility(EComponentMobility::Movable);
		// The path stays on the landscape below, so every vehicle goes straight over it.
		Mesh->SetCanEverAffectNavigation(false);
		Mesh->SetStaticMesh(Box);
		constexpr float BoxSize = 100.f;
		Part->SetActorScale3D(FVector(Length, HalfWidth * 2.f, DeckThickness) / BoxSize);
	};
	const FVector Top(M_Middle.X, M_Middle.Y, M_DeckTop);
	const FVector RampMiddle(DeckHalfLength + DeckRampLength * 0.5f, 0.f, 0.f);
	const FVector HalfDown(0.f, 0.f, DeckHeight * 0.5f);
	PlaceBox(Top, 0.f, DeckHalfLength * 2.f);
	PlaceBox(Top - RampMiddle - HalfDown, RampPitch, RampSlope);
	PlaceBox(Top + RampMiddle - HalfDown, -RampPitch, RampSlope);
}

void URunningGearTestSubsystem::SpawnTank(UWorld& World, const int32 TankIndex)
{
	using namespace RunningGearTestPrivate;
	const bool bIsCourse = M_Mode == ERunningGearTestMode::Course;
	const float LaneSpacing = bIsCourse ? CourseLaneSpacing : PerfLaneSpacing;
	const float DriveDistance = bIsCourse ? CourseLength : PerfDriveDistance;
	const int32 Row = TankIndex / M_NumTanksPerRow;
	const int32 Lane = TankIndex % M_NumTanksPerRow;
	const int32 NumRows = FMath::DivideAndRoundUp(M_NumTanks, M_NumTanksPerRow);
	// The drive goes from one side of the middle to the other; tanks that are only spawned stand around the middle.
	const bool bStaysInPlace = M_Mode == ERunningGearTestMode::Spawn || M_Mode == ERunningGearTestMode::Gallery;
	const float FrontX = bStaysInPlace
		? NumRows * PerfRowSpacing * 0.5f
		: -DriveDistance * 0.5f + NumRows * PerfRowSpacing * 0.5f;
	FVector Location(
		M_Middle.X + FrontX - Row * PerfRowSpacing,
		M_Middle.Y + (Lane - (M_NumTanksPerRow - 1) * 0.5f) * LaneSpacing,
		0.f);
	if (bM_Stacks)
	{
		// The two places of the Paris film, 22 cm apart; the pairs far from each other.
		constexpr float PairSpacing = 3000.f;
		constexpr int32 PairsPerRow = 4;
		const int32 Pair = TankIndex / 2;
		const bool bIsUpper = TankIndex % 2 == 1;
		Location = FVector(M_Middle.X + (Pair / PairsPerRow) * PairSpacing + (bIsUpper ? -18.91f : 0.f) + (bIsUpper && bM_Tips ? 1500.f : 0.f),
			M_Middle.Y + (Pair % PairsPerRow) * PairSpacing + (bIsUpper ? 10.95f : 0.f), 0.f);
	}
	FHitResult Ground;
	const FVector TraceOffset(0.f, 0.f, GroundTraceHalfHeight);
	if (not World.LineTraceSingleByChannel(
		Ground, Location + TraceOffset, Location - TraceOffset, COLLISION_TRACE_LANDSCAPE))
	{
		UE_LOG(LogRTSRunningGear, Error, TEXT("RTS_RUNNING_GEAR no ground at %s"), *Location.ToCompactString());
		return;
	}
	Location.Z = Ground.ImpactPoint.Z + SpawnHeight;
	FActorSpawnParameters SpawnParameters;
	SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	FRotator Rotation = FRotationMatrix::MakeFromZX(Ground.ImpactNormal, FVector::ForwardVector).Rotator();
	if (bM_Stacks)
	{
		Rotation = FRotator(0.f, TankIndex % 2 == 1 ? 137.99f : -179.19f, bM_Tips ? 90.f + 15.f * (TankIndex % 7) : 0.f);
		Location.Z += bM_Tips ? 200.f : 0.f;
	}
	FRunningGearTestTank TestTank;
	TestTank.ClassIndex = TankIndex % M_TankClasses.Num();
	TestTank.Tank = World.SpawnActor<ATrackedTankMaster>(
		M_TankClasses[TestTank.ClassIndex], Location, Rotation, SpawnParameters);
	TestTank.Home = Ground.ImpactPoint;
	if (TestTank.Tank.IsValid())
	{
		if (bIsCourse)
		{
			InitWheelCourse(TestTank);
			KeepWheelPoseTicking(TestTank);
		}
		M_Tanks.Add(MoveTemp(TestTank));
	}
}

// ---------------------------------------------------------------------------------------------------------------
// Orders

void URunningGearTestSubsystem::WatchStacks(UWorld& World, const float DeltaTime)
{
	constexpr float OrderSeconds = 4.f;
	constexpr float EndSeconds = 16.f;
	if (M_StackWorst.IsEmpty())
	{
		M_StackWorst.Init(FVector4(0., 0., 0., 0.), M_Tanks.Num());
		M_StackLast.Init(FQuat::Identity, M_Tanks.Num());
	}
	const float Before = M_StackSeconds;
	M_StackSeconds += DeltaTime;
	const bool bGivesOrders = not bM_Tips && Before < OrderSeconds && M_StackSeconds >= OrderSeconds;
	const bool bEnds = Before < EndSeconds && M_StackSeconds >= EndSeconds;
	for (int32 Index = 0; Index < M_Tanks.Num(); ++Index)
	{
		ATrackedTankMaster* const Tank = M_Tanks[Index].Tank.Get();
		if (not IsValid(Tank))
		{
			continue;
		}
		const FTransform Hull = Tank->GetTankMesh()->GetComponentTransform();
		const FVector TraceOffset(0.f, 0.f, 3000.f);
		FHitResult Ground;
		World.LineTraceSingleByChannel(Ground, Hull.GetLocation() + TraceOffset, Hull.GetLocation() - TraceOffset, COLLISION_TRACE_LANDSCAPE);
		const double Height = Hull.GetLocation().Z - Ground.ImpactPoint.Z;
		const double Tilt = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(Hull.GetUnitAxis(EAxis::Z).Z, -1., 1.)));
		const double Turn = Before > 0.5f ? FMath::RadiansToDegrees(Hull.GetRotation().AngularDistance(M_StackLast[Index])) : 0.;
		M_StackLast[Index] = Hull.GetRotation();
		FVector4& Worst = M_StackWorst[Index];
		if (Before > 0.5f)
		{
			Worst = FVector4(FMath::Max(Worst.X, Height), FMath::Max(Worst.Y, Tilt), FMath::Max(Worst.Z, Turn), Worst.W + (Tilt > 45. ? DeltaTime : 0.));
		}
		if (bGivesOrders && Index % 2 == 0)
		{
			const FRotator Heading(0.f, Tank->GetActorRotation().Yaw, 0.f);
			Tank->MoveToLocation(Tank->GetActorLocation() + Heading.Vector() * 1200.f, true, Heading, true);
		}
		if (FMath::Fmod(Before, 0.5f) > FMath::Fmod(M_StackSeconds, 0.5f) && Index < 6)
		{
			UE_LOG(LogRTSRunningGear, Display, TEXT("RTS_RUNNING_GEAR stack t=%.1f tank=%d height=%.0f tilt=%.1f"), M_StackSeconds, Index, Height, Tilt);
		}
		if (bEnds)
		{
			UE_LOG(LogRTSRunningGear, Display, TEXT("RTS_RUNNING_GEAR stackend class=%s tank=%d highest=%.0f most_tilt=%.1f most_turn_per_frame=%.1f tipped_s=%.1f end_height=%.0f end_tilt=%.1f moved=%.0f"),
				*Tank->GetClass()->GetName(), Index, Worst.X, Worst.Y, Worst.Z, Worst.W, Height, Tilt, FVector::Dist2D(Hull.GetLocation(), M_Tanks[Index].Home));
		}
	}
	if (bEnds)
	{
		FPlatformMisc::RequestExit(false, TEXT("RunningGearTest"));
	}
}

void URunningGearTestSubsystem::StartLeg()
{
	for (int32 TankIndex = 0; TankIndex < M_Tanks.Num(); ++TankIndex)
	{
		if (M_Tanks[TankIndex].Tank.IsValid())
		{
			OrderTank(M_Tanks[TankIndex], TankIndex);
		}
	}
	bM_IsMeasuring = false;
	EnterStep(ERunningGearTestStep::Driving);
}

void URunningGearTestSubsystem::TraceDrive() const
{
	constexpr float SecondsBetweenLines = 3.f;
	const float Seconds = GetSecondsInStep();
	if (FMath::Fmod(Seconds, SecondsBetweenLines) >= GetWorld()->GetDeltaSeconds())
	{
		return;
	}
	for (int32 TankIndex = 0; TankIndex < M_Tanks.Num(); ++TankIndex)
	{
		ATrackedTankMaster* const Tank = M_Tanks[TankIndex].Tank.Get();
		USkeletalMeshComponent* const Mesh = IsValid(Tank) ? Tank->GetTankMesh() : nullptr;
		if (not IsValid(Mesh))
		{
			continue;
		}
		const FVector FromHome = Tank->GetActorLocation() - M_Tanks[TankIndex].Home;
		UE_LOG(LogRTSRunningGear, Display,
		       TEXT("RTS_RUNNING_GEAR trace t=%.0f tank=%d from_home=%s speed=%.0f simulates=%d awake=%d ability=%d"),
		       Seconds, TankIndex, *FromHome.ToCompactString(), Mesh->GetPhysicsLinearVelocity().Size(),
		       Mesh->IsSimulatingPhysics(), Mesh->IsAnyRigidBodyAwake(), static_cast<int32>(Tank->GetActiveCommandID()));
	}
}

void URunningGearTestSubsystem::OrderDeploy() const
{
	for (const FRunningGearTestTank& TestTank : M_Tanks)
	{
		if (ANomadicVehicle* const Truck = Cast<ANomadicVehicle>(TestTank.Tank.Get()))
		{
			const ECommandQueueError Error = Truck->CreateBuildingAtLocation(
				Truck->GetActorLocation(), FRotator::ZeroRotator, true);
			UE_LOG(LogRTSRunningGear, Display, TEXT("RTS_RUNNING_GEAR deploy class=%s ordered=%d"),
			       *Truck->GetClass()->GetName(), Error == ECommandQueueError::NoError);
		}
	}
}

void URunningGearTestSubsystem::TickDeploying()
{
	constexpr float BuildingStandsSeconds = 6.f;
	constexpr float FoldSeconds = 14.f;
	static const bool bWatchesFolds = FParse::Param(FCommandLine::Get(), TEXT("RGFolds"));
	if (bWatchesFolds && GetSecondsInStep() < FoldSeconds)
	{
		WatchFolds();
		return;
	}
	bool bAreAllBuildings = true;
	for (const FRunningGearTestTank& TestTank : M_Tanks)
	{
		ANomadicVehicle* const Truck = Cast<ANomadicVehicle>(TestTank.Tank.Get());
		if (IsValid(Truck) && Truck->GetNomadicStatus() != ENomadStatus::Building)
		{
			// The animations need a renderer.
			(void)Truck->ShippingTest_ForceFinishConversionToBuilding();
			bAreAllBuildings = false;
		}
	}
	if (not bAreAllBuildings || GetSecondsInStep() < BuildingStandsSeconds)
	{
		return;
	}
	for (const FRunningGearTestTank& TestTank : M_Tanks)
	{
		M_PlayerController->ConvertBackToVehicle(TestTank.Tank.Get());
	}
	EnterStep(ERunningGearTestStep::PackingUp);
}

void URunningGearTestSubsystem::WatchFolds() const
{
	const float Seconds = GetSecondsInStep();
	const bool bReports = FMath::Fmod(Seconds, 1.f) < GetWorld()->GetDeltaSeconds();
	for (const FRunningGearTestTank& TestTank : M_Tanks)
	{
		USkeletalMeshComponent* const Mesh = TestTank.Tank.IsValid() ? TestTank.Tank->GetTankMesh() : nullptr;
		if (not IsValid(Mesh) || not IsValid(Mesh->GetSkeletalMeshAsset()))
		{
			continue;
		}
		Mesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
		Mesh->bEnableUpdateRateOptimizations = false;
		Mesh->bNoSkeletonUpdate = false;
		Mesh->SetComponentTickEnabled(true);
		if (not bReports)
		{
			continue;
		}
		const FReferenceSkeleton& Skeleton = Mesh->GetSkeletalMeshAsset()->GetRefSkeleton();
		const TArray<FTransform>& Pose = Mesh->GetBoneSpaceTransforms();
		FString Folds;
		for (int32 Bone = 0; Bone < FMath::Min(Skeleton.GetNum(), Pose.Num()); ++Bone)
		{
			if (Skeleton.GetBoneName(Bone).ToString().Contains(TEXT("Fence")))
			{
				const double Angle = Pose[Bone].GetRotation().AngularDistance(Skeleton.GetRefBonePose()[Bone].GetRotation());
				Folds += FString::Printf(TEXT(" %s=%.0f"), *Skeleton.GetBoneName(Bone).ToString(), FMath::RadiansToDegrees(Angle));
			}
		}
		UE_LOG(LogRTSRunningGear, Display, TEXT("RTS_RUNNING_GEAR folds t=%.0f class=%s anim=%s%s"), Seconds,
			*TestTank.Tank->GetClass()->GetName(), *GetNameSafe(Mesh->GetAnimInstance() ? Mesh->GetAnimInstance()->GetClass() : nullptr), *Folds);
	}
}

void URunningGearTestSubsystem::TickPackingUp()
{
	for (const FRunningGearTestTank& TestTank : M_Tanks)
	{
		const ANomadicVehicle* const Truck = Cast<ANomadicVehicle>(TestTank.Tank.Get());
		if (IsValid(Truck) && Truck->GetNomadicStatus() != ENomadStatus::Truck)
		{
			return;
		}
	}
	if (M_PackedUpSeconds < 0.f)
	{
		M_PackedUpSeconds = GetSecondsInStep();
		UE_LOG(LogRTSRunningGear, Display, TEXT("RTS_RUNNING_GEAR trucks again after %.0f s"), M_PackedUpSeconds);
	}
	if (GetSecondsInStep() - M_PackedUpSeconds >= RunningGearTestPrivate::SettleSeconds)
	{
		ReportStanding();
		StartLeg();
	}
}

void URunningGearTestSubsystem::OrderTank(FRunningGearTestTank& TestTank, const int32 TankIndex)
{
	using namespace RunningGearTestPrivate;
	const bool bIsWayOut = M_LegIndex % 2 == 0;
	const FVector Home = TestTank.Home;
	const int32 ClassIndex = TestTank.ClassIndex;
	const TWeakObjectPtr<ATrackedTankMaster> Tank = TestTank.Tank;
	FRunningGearWheelCourse WheelCourse = MoveTemp(TestTank.WheelCourse);
	TestTank = FRunningGearTestTank();
	TestTank.WheelCourse = MoveTemp(WheelCourse);
	TestTank.Home = Home;
	TestTank.ClassIndex = ClassIndex;
	TestTank.Tank = Tank;
	TestTank.LastLocation = Tank->GetActorLocation();
	TestTank.LastUp = Tank->GetActorUpVector();
	TestTank.Goal = Home;
	if (bIsWayOut && M_Mode == ERunningGearTestMode::Course)
	{
		TestTank.Goal.X += CourseLength;
		TestTank.GoalYaw = CourseFinalYaw;
	}
	if (bIsWayOut && M_Mode == ERunningGearTestMode::Perf)
	{
		const int32 LaneInGroup = (TankIndex % M_NumTanksPerRow) % PerfCrossingLanes;
		TestTank.Goal.X += PerfDriveDistance;
		TestTank.Goal.Y += (PerfCrossingLanes - 1 - 2 * LaneInGroup) * PerfLaneSpacing;
	}
	FHitResult Ground;
	const FVector TraceOffset(0.f, 0.f, GroundTraceHalfHeight);
	if (GetWorld()->LineTraceSingleByChannel(
		Ground, TestTank.Goal + TraceOffset, TestTank.Goal - TraceOffset, COLLISION_TRACE_LANDSCAPE))
	{
		TestTank.Goal = Ground.ImpactPoint;
	}
	const bool bTurnsAtGoal = M_Mode == ERunningGearTestMode::Course;
	Tank->MoveToLocation(TestTank.Goal, true, FRotator(0.f, TestTank.GoalYaw, 0.f), bTurnsAtGoal);
}

void URunningGearTestSubsystem::FinishLeg()
{
	++M_LegIndex;
	const int32 NumLegs = M_Mode == ERunningGearTestMode::Course
		? RunningGearTestPrivate::CourseLegs
		: RunningGearTestPrivate::PerfLegs;
	if (M_LegIndex < NumLegs)
	{
		StartLeg();
		return;
	}
	if (M_Mode == ERunningGearTestMode::Course)
	{
		ReportWheelCourse();
	}
	UE_LOG(LogRTSRunningGear, Display, TEXT("RTS_RUNNING_GEAR RESULT DONE"));
	M_Step = ERunningGearTestStep::Finished;
	FPlatformMisc::RequestExit(false, TEXT("RunningGearTest"));
}

// ---------------------------------------------------------------------------------------------------------------
// Course

void URunningGearTestSubsystem::TickCourse(const float DeltaTime)
{
	if (not M_WheelVideoDir.IsEmpty() && M_WheelVideoFrames == RunningGearTestPrivate::WheelVideoFrames)
	{
		UE_LOG(LogRTSRunningGear, Display, TEXT("RTS_RUNNING_GEAR wheel_video frames=%d"), M_WheelVideoFrames);
		M_Step = ERunningGearTestStep::Finished;
		FPlatformMisc::RequestExit(false, TEXT("RunningGearWheelVideo"));
		return;
	}
	TakeWheelVideoFrame();
	bool bIsEveryoneDone = GetSecondsInStep() > RunningGearTestPrivate::SettleSeconds;
	for (FRunningGearTestTank& TestTank : M_Tanks)
	{
		if (not TestTank.Tank.IsValid())
		{
			continue;
		}
		SampleTank(TestTank, DeltaTime);
		bIsEveryoneDone &= TestTank.Tank->GetIsUnitIdle();
	}
	if (bIsEveryoneDone || GetSecondsInStep() > RunningGearTestPrivate::CourseMaxSeconds)
	{
		ReportCourseLeg();
		FinishLeg();
	}
}

void URunningGearTestSubsystem::SampleTank(FRunningGearTestTank& TestTank, const float DeltaTime)
{
	const ATrackedTankMaster& Tank = *TestTank.Tank;
	const FVector Location = Tank.GetActorLocation();
	const FVector Up = Tank.GetActorUpVector();
	const FVector Velocity = (Location - TestTank.LastLocation) / FMath::Max(DeltaTime, UE_KINDA_SMALL_NUMBER);
	const bool bIsMoving = Velocity.Size2D() > RunningGearTestPrivate::MovingSpeed;
	SampleWheelCourse(TestTank, bIsMoving, DeltaTime);
	KeepWheelPoseTicking(TestTank);
	if (bIsMoving && TestTank.NumSamples > 0)
	{
		const double Jolt = (Velocity.Z - TestTank.LastVelocity.Z) / DeltaTime;
		const double TiltRate = FMath::RadiansToDegrees(
			FMath::Acos(FMath::Clamp(FVector::DotProduct(Up, TestTank.LastUp), -1.0, 1.0))) / DeltaTime;
		TestTank.VerticalJoltSquaredSum += FMath::Square(Jolt);
		TestTank.TiltRateSquaredSum += FMath::Square(TiltRate);
		SamplePath(TestTank);
		SampleRide(TestTank);
	}
	TestTank.NumSamples += bIsMoving ? 1 : 0;
	TestTank.SteepestTilt = FMath::Max(TestTank.SteepestTilt, FMath::RadiansToDegrees(FMath::Acos(Up.Z)));
	TestTank.DistanceDriven += FVector::Dist2D(Location, TestTank.LastLocation);
	TestTank.LastLocation = Location;
	TestTank.LastVelocity = Velocity;
	TestTank.LastUp = Up;
	constexpr float OrderTakesEffectSeconds = 2.f;
	if (TestTank.ArrivalSeconds < 0.f && GetSecondsInStep() > OrderTakesEffectSeconds
		&& TestTank.Tank->GetIsUnitIdle())
	{
		TestTank.ArrivalSeconds = GetSecondsInStep();
	}
}

void URunningGearTestSubsystem::SamplePath(FRunningGearTestTank& TestTank) const
{
	const AAITankMaster* const Controller = TestTank.Tank->GetAIController();
	const UPathFollowingComponent* const PathFollowing = IsValid(Controller)
		? Controller->GetPathFollowingComponent()
		: nullptr;
	if (IsValid(PathFollowing) && PathFollowing->GetPath().IsValid())
	{
		TestTank.Path.Reset();
		for (const FNavPathPoint& PathPoint : PathFollowing->GetPath()->GetPathPoints())
		{
			TestTank.Path.Add(FVector2D(PathPoint.Location));
		}
	}
	if (TestTank.Path.Num() < 2)
	{
		return;
	}
	const double PathError = RunningGearTestPrivate::GetDistanceToPath(
		TestTank.Path, FVector2D(TestTank.Tank->GetActorLocation()));
	TestTank.PathErrorSum += PathError;
	TestTank.WorstPathError = FMath::Max(TestTank.WorstPathError, PathError);
	++TestTank.NumPathSamples;
}

void URunningGearTestSubsystem::SampleRide(FRunningGearTestTank& TestTank) const
{
	const ATrackedTankMaster& Tank = *TestTank.Tank;
	if (const UTrackSuspensionComponent* const Suspension = Tank.FindComponentByClass<UTrackSuspensionComponent>())
	{
		TestTank.CarriedShareSum += Suspension->GetCarriedShare();
	}
	const FVector Location = Tank.GetActorLocation();
	// Only where the whole vehicle is on the flat top.
	constexpr float LongestHalfVehicle = 700.f;
	if (bM_HasDeck && FMath::Abs(Location.X - M_Middle.X) < RunningGearTestPrivate::DeckHalfLength - LongestHalfVehicle)
	{
		const UTrackSuspensionComponent* const Suspension = Tank.FindComponentByClass<UTrackSuspensionComponent>();
		TestTank.DeckCarriedShareSum += Suspension ? Suspension->GetCarriedShare() : 0.f;
		TestTank.DeckHeightSum += Location.Z - M_DeckTop;
		TestTank.LowestDeckHeight = FMath::Min(TestTank.LowestDeckHeight, Location.Z - M_DeckTop);
		++TestTank.NumDeckSamples;
	}
	const FVector TraceOffset(0.f, 0.f, RunningGearTestPrivate::GroundTraceHalfHeight);
	FHitResult Ground;
	if (GetWorld()->LineTraceSingleByChannel(
		Ground, Location + TraceOffset, Location - TraceOffset, COLLISION_TRACE_LANDSCAPE))
	{
		TestTank.RideHeightSum += Location.Z - Ground.ImpactPoint.Z;
	}
}

void URunningGearTestSubsystem::InitWheelCourse(FRunningGearTestTank& TestTank) const
{
	USkeletalMeshComponent* const Mesh = TestTank.Tank->GetTankMesh();
	const USkeletalMesh* const Asset = IsValid(Mesh) ? Mesh->GetSkeletalMeshAsset() : nullptr;
	if (not IsValid(Asset))
	{
		return;
	}
	FRunningGearWheelCourse& Course = TestTank.WheelCourse;
	if (const UTrackRunningGearData* const Data = UTrackRunningGearData::FindOn(Asset))
	{
		if (Data->Layout.LinksPerSide == 0)
		{
			Course.bWheeled = true;
			Course.bSprung = true;
			Mesh->SetForcedLOD(1);
			RunningGearTestPrivate::SetUpSprungCourseWheels(Course, *Mesh, *Asset, Data->Layout);
		}
		return;
	}
	if (not IsValid(Cast<UWheeledAnimationInstance>(Mesh->GetAnimInstance())))
	{
		return;
	}
	Course.bWheeled = true;
	Mesh->SetForcedLOD(1);
	for (const FString& BoneName : M_LegacyWheelBones)
	{
		RunningGearTestPrivate::AddCourseWheel(Course, *Mesh, FName(*BoneName), M_LegacyWheelRadius, false);
	}
}

void URunningGearTestSubsystem::KeepWheelPoseTicking(FRunningGearTestTank& TestTank) const
{
	if (TestTank.WheelCourse.Wheels.IsEmpty() || not TestTank.Tank.IsValid())
	{
		return;
	}
	USkeletalMeshComponent* const Mesh = TestTank.Tank->GetTankMesh();
	if (not IsValid(Mesh))
	{
		return;
	}
	// Tickable subsystems run after the optimizer's timers. Restore only this mesh for the next frame.
	Mesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	Mesh->bEnableUpdateRateOptimizations = false;
	Mesh->bNoSkeletonUpdate = false;
	Mesh->bPauseAnims = false;
	Mesh->SetComponentTickEnabled(true);
}

void URunningGearTestSubsystem::SampleWheelCourse(FRunningGearTestTank& TestTank, const bool bIsMoving,
                                                const float DeltaTime) const
{
	using namespace RunningGearTestPrivate;
	FRunningGearWheelCourse& Course = TestTank.WheelCourse;
	if (Course.Wheels.IsEmpty())
	{
		return;
	}
	USkeletalMeshComponent* const Mesh = TestTank.Tank->GetTankMesh();
	if (IsValid(Mesh) && Mesh->PoseTickedThisFrame() &&
		Mesh->GetCurrentBoneTransformFrame() != static_cast<uint32>(GFrameCounter))
	{
		// If evaluation is still in flight, this getter waits for the worker and publishes the completed pose.
		Mesh->GetBoneSpaceTransforms();
	}
	if (not HasFreshWheelPose(Mesh, Course))
	{
		++Course.MissedPoses;
		Course.bHasPreviousPose = false;
		Course.bHasPreviousStates = false;
		for (FRunningGearTestWheel& Wheel : Course.Wheels)
		{
			Wheel.CurveFrames = 0;
		}
		return;
	}
	Course.WrongTimeSteps += FMath::IsNearlyEqual(DeltaTime, WheelFrameSeconds, WheelFrameTolerance) ? 0 : 1;
	Course.PosePairs += Course.bHasPreviousPose ? 1 : 0;
	const USprungWheelAnimInstance* const Anim = Cast<USprungWheelAnimInstance>(Mesh->GetAnimInstance());
	TArray<FSprungWheelState> States;
	if (IsValid(Anim))
	{
		Anim->CopyWheelStates(States);
	}
	const FTransform Chassis = Mesh->GetComponentTransform();
	const FWheelCourseTravel Travel = Course.bHasPreviousPose ? GetWheelCourseTravel(Course, Chassis, bIsMoving)
	                                                       : FWheelCourseTravel();
	const double HeightScale = FMath::Abs(Chassis.GetScale3D().Z);
	const bool bHaveStates = HasWheelStates(States, Course);
	Course.MissedStates += Course.bSprung && not bHaveStates ? 1 : 0;
	Course.SteerPairs += bHaveStates && Course.bHasPreviousStates ? 1 : 0;
	for (FRunningGearTestWheel& Wheel : Course.Wheels)
	{
		const FTransform& PosedBone = Mesh->GetComponentSpaceTransforms()[Wheel.BoneIndex];
		const double Height = PosedBone.GetLocation().Z * HeightScale;
		if (Course.bHasPreviousPose)
		{
			Wheel.MaxHeightStep = FMath::Max(Wheel.MaxHeightStep, FMath::Abs(Height - Wheel.LastHeight));
		}
		Wheel.LastHeight = Height;
		if (bIsMoving)
		{
			SampleTyreGap(*GetWorld(), Course, Chassis.TransformPosition(PosedBone.GetLocation()), Wheel.Radius * HeightScale);
		}
		if (bHaveStates)
		{
			SampleSprungWheel(Wheel, *FindWheelState(States, Wheel.Bone), Travel, Course.bHasPreviousStates);
		}
		else
		{
			Wheel.CurveFrames = 0;
		}
	}
	Course.LastChassisPose = Chassis;
	Course.bHasPreviousPose = true;
	Course.bHasPreviousStates = bHaveStates;
}

void URunningGearTestSubsystem::ReportWheelCourse() const
{
	TMap<int32, TArray<float>> GapsByClass;
	for (int32 TankIndex = 0; TankIndex < M_Tanks.Num(); ++TankIndex)
	{
		const FRunningGearTestTank& TestTank = M_Tanks[TankIndex];
		const FRunningGearWheelCourse& Course = TestTank.WheelCourse;
		if (not Course.bWheeled)
		{
			continue;
		}
		GapsByClass.FindOrAdd(TestTank.ClassIndex).Append(Course.Gaps);
		UE_LOG(LogRTSRunningGear, Display,
		       TEXT("RTS_RUNNING_GEAR wheel_pose tank=%d wheels=%d sprung=%d ground=%d missed_ground=%d missed_poses=%d ")
		       TEXT("pose_pairs=%d steer_pairs=%d missed_states=%d wrong_steps=%d missing_bones=%d"),
		       TankIndex, Course.Wheels.Num(), Course.bSprung, Course.Gaps.Num(), Course.MissedGround, Course.MissedPoses,
		       Course.PosePairs, Course.SteerPairs, Course.MissedStates, Course.WrongTimeSteps, Course.MissingBones);
		for (const FRunningGearTestWheel& Wheel : Course.Wheels)
		{
			UE_LOG(LogRTSRunningGear, Display,
			       TEXT("RTS_RUNNING_GEAR wheel_detail tank=%d bone=%s height_step_cm=%.6f steer_step_deg=%.6f steered=%d ")
			       TEXT("straight_cm=%.6f rolled_cm=%.6f curve_samples=%d curve_wrong=%d"),
			       TankIndex, *Wheel.Bone.ToString(), Wheel.MaxHeightStep, Wheel.MaxSteerStep, Wheel.bSteered,
			       Wheel.StraightDriven, Wheel.StraightRolled, Wheel.CurveSamples, Wheel.WrongCurveSamples);
		}
	}
	for (TPair<int32, TArray<float>>& ClassGaps : GapsByClass)
	{
		TArray<float>& Gaps = ClassGaps.Value;
		if (Gaps.IsEmpty())
		{
			continue;
		}
		double TotalGap = 0.0;
		int32 UnderLimit = 0;
		for (const float Gap : Gaps)
		{
			TotalGap += Gap;
			UnderLimit += Gap < RunningGearTestPrivate::TyreGapLimit ? 1 : 0;
		}
		Gaps.Sort();
		const int32 Rank95 = FMath::CeilToInt(Gaps.Num() * 0.95);
		UE_LOG(LogRTSRunningGear, Display,
		       TEXT("RTS_RUNNING_GEAR wheel_ground class=%s ground=%d avg_cm=%.6f p95_cm=%.6f under_6cm=%d"),
		       *M_TankClasses[ClassGaps.Key]->GetName(), Gaps.Num(), TotalGap / Gaps.Num(), Gaps[Rank95 - 1], UnderLimit);
	}
}

void URunningGearTestSubsystem::ReportCourseLeg() const
{
	for (int32 TankIndex = 0; TankIndex < M_Tanks.Num(); ++TankIndex)
	{
		const FRunningGearTestTank& TestTank = M_Tanks[TankIndex];
		const ATrackedTankMaster* const Tank = TestTank.Tank.Get();
		if (not IsValid(Tank))
		{
			continue;
		}
		const int32 NumSamples = FMath::Max(1, TestTank.NumSamples);
		UE_LOG(LogRTSRunningGear, Display,
		       TEXT("RTS_RUNNING_GEAR course leg=%d tank=%d class=%s arrived_s=%.2f driven_m=%.1f avg_speed=%.0f "
			       "path_error_avg=%.1f path_error_max=%.1f goal_error=%.0f yaw_error=%.1f tilt_max=%.1f "
			       "tilt_rate_rms=%.2f jolt_rms=%.0f springs_carry=%.2f ride_height=%.1f"),
		       M_LegIndex, TankIndex, *Tank->GetClass()->GetName(), TestTank.ArrivalSeconds,
		       TestTank.DistanceDriven / 100.0, TestTank.DistanceDriven / FMath::Max(1.f, TestTank.ArrivalSeconds),
		       TestTank.PathErrorSum / FMath::Max(1, TestTank.NumPathSamples), TestTank.WorstPathError,
		       FVector::Dist2D(Tank->GetActorLocation(), TestTank.Goal),
		       FMath::Abs(FMath::FindDeltaAngleDegrees(Tank->GetActorRotation().Yaw, TestTank.GoalYaw)),
		       TestTank.SteepestTilt, FMath::Sqrt(TestTank.TiltRateSquaredSum / NumSamples),
		       FMath::Sqrt(TestTank.VerticalJoltSquaredSum / NumSamples),
		       TestTank.CarriedShareSum / NumSamples, TestTank.RideHeightSum / NumSamples);
		if (bM_HasDeck)
		{
			const int32 NumDeckSamples = FMath::Max(1, TestTank.NumDeckSamples);
			UE_LOG(LogRTSRunningGear, Display,
			       TEXT("RTS_RUNNING_GEAR deck leg=%d class=%s samples=%d springs_carry=%.2f height=%.1f lowest=%.1f"),
			       M_LegIndex, *Tank->GetClass()->GetName(), TestTank.NumDeckSamples,
			       TestTank.DeckCarriedShareSum / NumDeckSamples, TestTank.DeckHeightSum / NumDeckSamples,
			       TestTank.LowestDeckHeight);
		}
	}
}

// ---------------------------------------------------------------------------------------------------------------
// Gallery

void URunningGearTestSubsystem::ReportStanding() const
{
	for (const FRunningGearTestTank& TestTank : M_Tanks)
	{
		const ATrackedTankMaster* const Tank = TestTank.Tank.Get();
		const USkeletalMeshComponent* const Mesh = IsValid(Tank) ? Tank->GetTankMesh() : nullptr;
		if (not IsValid(Mesh))
		{
			continue;
		}
		FString Materials;
		for (int32 SlotIndex = 0; SlotIndex < Mesh->GetNumMaterials(); ++SlotIndex)
		{
			const UMaterialInterface* const Material = Mesh->GetMaterial(SlotIndex);
			const UMaterialInstance* const Dynamic = Cast<UMaterialInstanceDynamic>(Material);
			Materials += TEXT("|") + GetNameSafe(Dynamic ? Dynamic->Parent.Get() : Material);
		}
		const UTrackSuspensionComponent* const Suspension = Tank->FindComponentByClass<UTrackSuspensionComponent>();
		const FVector Location = Tank->GetActorLocation();
		UE_LOG(LogRTSRunningGear, Display,
		       TEXT("RTS_RUNNING_GEAR standing class=%s mesh=%s anim=%s springs_carry=%.2f height=%.1f moved=%.0f "
			       "tilt=%.1f scale=%.2f materials=%s"),
		       *Tank->GetClass()->GetName(), *GetNameSafe(Mesh->GetSkeletalMeshAsset()),
		       *GetNameSafe(Mesh->GetAnimInstance() ? Mesh->GetAnimInstance()->GetClass() : nullptr),
		       IsValid(Suspension) ? Suspension->GetCarriedShare() : -1.f,
		       Location.Z - TestTank.Home.Z, FVector::Dist2D(Location, TestTank.Home),
		       FMath::RadiansToDegrees(FMath::Acos(Tank->GetActorUpVector().Z)), Mesh->GetComponentScale().X, *Materials);
	}
}

void URunningGearTestSubsystem::LiftFogOfWar(const UWorld& World) const
{
	// Vehicles of the enemy are hidden and stand in the dark otherwise.
	for (TActorIterator<AFowManager> It(&World); It; ++It)
	{
		TInlineComponentArray<UPostProcessComponent*> PostProcesses(*It);
		for (UPostProcessComponent* const PostProcess : PostProcesses)
		{
			PostProcess->bEnabled = false;
		}
	}
	for (const FRunningGearTestTank& TestTank : M_Tanks)
	{
		ATrackedTankMaster* const Tank = TestTank.Tank.Get();
		if (UFowComp* const Fow = IsValid(Tank) ? Tank->FindComponentByClass<UFowComp>() : nullptr)
		{
			Fow->StopFowParticipation();
			Tank->SetActorHiddenInGame(false);
		}
	}
}

void URunningGearTestSubsystem::TickGallery()
{
	using namespace RunningGearTestPrivate;
	if (not bM_TakesShots || GetSecondsInStep() > (M_Tanks.Num() * ShotsPerTank + GalleryWarmUpShots + 1) * SecondsPerGalleryShot)
	{
		M_LegIndex = PerfLegs;
		FinishLeg();
	}
}

// ---------------------------------------------------------------------------------------------------------------
// Perf

void URunningGearTestSubsystem::WatchTurns()
{
	const float NowSeconds = GetWorld()->GetTimeSeconds();
	if (not bM_WatchesTurns || NowSeconds < M_NextTurnWatchSeconds)
	{
		return;
	}
	M_NextTurnWatchSeconds = NowSeconds + RunningGearTestPrivate::SecondsBetweenTurnWatches;
	for (const FRunningGearTestTank& TestTank : M_Tanks)
	{
		if (TestTank.Tank.IsValid())
		{
			WatchTurn(*TestTank.Tank);
		}
	}
}

void URunningGearTestSubsystem::WatchTurn(const ATrackedTankMaster& Tank) const
{
	const AAITankMaster* const Controller = Tank.GetAIController();
	const UTrackPathFollowingComponent* const Following = IsValid(Controller)
		? Cast<UTrackPathFollowingComponent>(Controller->GetPathFollowingComponent())
		: nullptr;
	const UPrimitiveComponent* const Hull = Cast<UPrimitiveComponent>(Tank.GetRootComponent());
	if (not IsValid(Following) || not Following->GetIsFollowingPath() || not IsValid(Hull)
		|| Tank.GetVelocity().Size2D() > RunningGearTestPrivate::MovingSpeed)
	{
		return;
	}
	float Radius = 0.f;
	float HalfHeight = 0.f;
	Tank.GetSimpleCollisionCylinder(Radius, HalfHeight);
	const FVector Feet = Tank.GetNavAgentLocation();
	const FVector Target = Following->GetCurrentTargetLocation();
	const FVector Pivot = Hull->GetCenterOfMass() - Tank.GetActorLocation();
	const double TargetAngle = FMath::FindDeltaAngleDegrees(
		Tank.GetActorRotation().Yaw, (Target - Tank.GetActorLocation()).Rotation().Yaw);
	UE_LOG(
		LogRTSRunningGear, Display,
		TEXT("RTS_RUNNING_GEAR turn name=%s t=%.1f yaw=%.0f yaw_rate=%.0f speed=%.0f point=%d stuck=%d target_xy=%.0f target_z=%.0f feet_z=%.0f half_height=%.0f radius=%.0f accept=%.0f angle=%.0f pivot=%.0f,%.0f,%.0f"),
		*Tank.GetName(), GetWorld()->GetTimeSeconds(), Tank.GetActorRotation().Yaw,
		Hull->GetPhysicsAngularVelocityInDegrees().Z, Tank.GetVelocity().Size2D(),
		static_cast<int32>(Following->GetNextPathIndex()), Following->GetIsStuck() ? 1 : 0,
		FVector::Dist2D(Target, Tank.GetActorLocation()), Target.Z - Tank.GetActorLocation().Z,
		Feet.Z - Tank.GetActorLocation().Z, HalfHeight, Radius, Following->GetPathPointAcceptanceRadius(),
		TargetAngle, Pivot.X, Pivot.Y, Pivot.Z);
}

void URunningGearTestSubsystem::TickPerf()
{
	using namespace RunningGearTestPrivate;
	const double NowSeconds = FPlatformTime::Seconds();
	if (not bM_IsMeasuring)
	{
		if (GetSecondsInStep() < PerfWarmUpSeconds)
		{
			return;
		}
		bM_IsMeasuring = true;
		M_FrameTimes = FRunningGearFrameTimes();
		M_LastFrameRealSeconds = NowSeconds;
		if (bM_DumpsStats)
		{
			GEngine->Exec(GetWorld(), *FString::Printf(TEXT("stat dumpave -num=%d -ms=0.05"), StatDumpFrames));
		}
		return;
	}
	M_FrameTimes.Frame.Add(static_cast<float>((NowSeconds - M_LastFrameRealSeconds) * MillisecondsPerSecond));
	M_FrameTimes.GameThread += FPlatformTime::ToMilliseconds(GGameThreadTime);
	M_FrameTimes.RenderThread += FPlatformTime::ToMilliseconds(GRenderThreadTime);
	M_FrameTimes.RhiThread += FPlatformTime::ToMilliseconds(GRHIThreadTime);
	M_FrameTimes.Gpu += FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles(0));
	if (M_FrameTimes.Frame.Num() % FramesBetweenCounts == 0)
	{
		CountTanks();
	}
	if (GetSecondsInStep() >= PerfWarmUpSeconds + PerfMeasureSeconds)
	{
		ReportPerfLeg();
		FinishLeg();
	}
	// Taken last, so the counting of the test itself is not part of the next frame.
	M_LastFrameRealSeconds = FPlatformTime::Seconds();
}

void URunningGearTestSubsystem::CountTanks()
{
	for (const FRunningGearTestTank& TestTank : M_Tanks)
	{
		const ATrackedTankMaster* const Tank = TestTank.Tank.Get();
		if (not IsValid(Tank))
		{
			continue;
		}
		const URTSOptimizer* const Optimizer = Tank->FindComponentByClass<URTSOptimizer>();
		M_FrameTimes.MovingTanks += Tank->GetVelocity().Size2D() > RunningGearTestPrivate::MovingSpeed ? 1.0 : 0.0;
		M_FrameTimes.TanksInView += IsValid(Optimizer) && Optimizer->GetIsInFOV() ? 1.0 : 0.0;
	}
	++M_FrameTimes.NumCounts;
}

FString URunningGearTestSubsystem::GetScreenSizes() const
{
	TArray<float> ScreenSizes;
	for (const FRunningGearTestTank& TestTank : M_Tanks)
	{
		const ATrackedTankMaster* const Tank = TestTank.Tank.Get();
		const USkeletalMeshComponent* const Mesh = IsValid(Tank) ? Tank->GetTankMesh() : nullptr;
		if (IsValid(Mesh) && Mesh->WasRecentlyRendered())
		{
			ScreenSizes.Add(2.f * FMath::Sqrt(Mesh->MaxDistanceFactor));
		}
	}
	ScreenSizes.Sort();
	return ScreenSizes.IsEmpty()
		? FString(TEXT("none"))
		: FString::Printf(TEXT("%.3f/%.3f/%.3f"), ScreenSizes[0], RunningGearTestPrivate::GetPercentile(ScreenSizes, 0.5f),
			ScreenSizes.Last());
}

void URunningGearTestSubsystem::ReportPerfLeg() const
{
	using namespace RunningGearTestPrivate;
	TArray<float> SortedFrames = M_FrameTimes.Frame;
	SortedFrames.Sort();
	double FrameSum = 0.0;
	for (const float FrameMilliseconds : SortedFrames)
	{
		FrameSum += FrameMilliseconds;
	}
	const int32 NumFrames = FMath::Max(1, SortedFrames.Num());
	const int32 NumCounts = FMath::Max(1, M_FrameTimes.NumCounts);
	UE_LOG(LogRTSRunningGear, Display,
	       TEXT("RTS_RUNNING_GEAR perf view=%s class=%s tanks=%d frames=%d avg_ms=%.2f p50_ms=%.2f p95_ms=%.2f "
		       "p99_ms=%.2f max_ms=%.2f game_ms=%.2f render_ms=%.2f rhi_ms=%.2f gpu_ms=%.2f moving=%.0f in_view=%.0f "
		       "alive=%d screen_sizes=%s"),
	       M_LegIndex == 0 ? TEXT("overview") : TEXT("battle"), *M_TankClasses[0]->GetName(), M_Tanks.Num(),
	       SortedFrames.Num(), FrameSum / NumFrames, GetPercentile(SortedFrames, 0.5f),
	       GetPercentile(SortedFrames, 0.95f), GetPercentile(SortedFrames, 0.99f), GetPercentile(SortedFrames, 1.f),
	       M_FrameTimes.GameThread / NumFrames, M_FrameTimes.RenderThread / NumFrames,
	       M_FrameTimes.RhiThread / NumFrames, M_FrameTimes.Gpu / NumFrames,
	       M_FrameTimes.MovingTanks / NumCounts, M_FrameTimes.TanksInView / NumCounts,
	       Algo::CountIf(M_Tanks, [](const FRunningGearTestTank& TestTank) { return TestTank.Tank.IsValid(); }),
	       *GetScreenSizes());
}

// ---------------------------------------------------------------------------------------------------------------
// Camera

void URunningGearTestSubsystem::UpdateCamera(UWorld& World)
{
	using namespace RunningGearTestPrivate;
	if (M_Mode == ERunningGearTestMode::Spawn || not M_PlayerController.IsValid())
	{
		return;
	}
	if (not M_Camera.IsValid())
	{
		M_Camera = World.SpawnActor<ACameraActor>();
		if (not M_Camera.IsValid())
		{
			return;
		}
		M_Camera->GetCameraComponent()->bConstrainAspectRatio = false;
	}
	// Fixed over the middle of the drive, the same in every run whatever the tanks do.
	FVector LookAt(M_Middle, 0.f);
	FVector Offset(-OverviewBack, 0.f, OverviewHeight);
	const bool bIsBattleView = M_Mode == ERunningGearTestMode::Perf && M_LegIndex > 0;
	if (bIsBattleView)
	{
		FHitResult Ground;
		const FVector TraceOffset(0.f, 0.f, GroundTraceHalfHeight);
		World.LineTraceSingleByChannel(Ground, LookAt + TraceOffset, LookAt - TraceOffset, COLLISION_TRACE_LANDSCAPE);
		LookAt = Ground.bBlockingHit ? Ground.ImpactPoint : LookAt;
		Offset = FVector(-BattleViewBack, 0.f, BattleViewHeight);
	}
	const bool bIsCloseView = M_Mode == ERunningGearTestMode::Course && not M_Tanks.IsEmpty() && M_Tanks[0].Tank.IsValid();
	if (bIsCloseView)
	{
		const ATrackedTankMaster& Tank = *M_Tanks[M_NumShots % M_Tanks.Num()].Tank;
		LookAt = Tank.GetActorLocation() + FVector(0.f, 0.f, 70.f);
		// Always from the side the sun of the test map shines on.
		Offset = FVector(Tank.GetActorForwardVector().X * CloseViewSide * 0.35f, CloseViewSide, CloseViewHeight);
		if (not M_WheelVideoDir.IsEmpty())
		{
			constexpr float WheelVideoFov = 72.f;
			constexpr double CameraClearance = 80.0;
			M_Camera->GetCameraComponent()->SetFieldOfView(WheelVideoFov);
			Offset = FRotator(0.f, Tank.GetActorRotation().Yaw, 0.f).RotateVector(FVector(100.f, 540.f, 65.f));
			const FVector DesiredCamera = LookAt + Offset;
			const FVector TraceOffset(0.f, 0.f, GroundTraceHalfHeight);
			FHitResult Ground;
			if (World.LineTraceSingleByChannel(Ground, DesiredCamera + TraceOffset, DesiredCamera - TraceOffset,
			                                   COLLISION_TRACE_LANDSCAPE))
			{
				Offset.Z = FMath::Max(Offset.Z, Ground.ImpactPoint.Z + CameraClearance - LookAt.Z);
			}
		}
	}
	const int32 GalleryShot = M_Step == ERunningGearTestStep::Driving
		? FMath::Max(0, FMath::FloorToInt32(GetSecondsInStep() / SecondsPerGalleryShot) - GalleryWarmUpShots)
		: 0;
	const bool bIsGallery = M_Mode == ERunningGearTestMode::Gallery && not M_Tanks.IsEmpty();
	if (bIsGallery)
	{
		const FRunningGearTestTank& TestTank = M_Tanks[FMath::Min(GalleryShot / ShotsPerTank, M_Tanks.Num() - 1)];
		if (TestTank.Tank.IsValid())
		{
			const ATrackedTankMaster& Tank = *TestTank.Tank;
			const float Size = Tank.GetTankMesh() ? Tank.GetTankMesh()->Bounds.SphereRadius : CloseViewSide * 0.5f;
			const bool bIsSideView = GalleryShot % ShotsPerTank == 0;
			LookAt = Tank.GetTankMesh() ? Tank.GetTankMesh()->Bounds.Origin : Tank.GetActorLocation();
			// Always from the side the sun of the test map shines on.
			Offset = Tank.GetActorRotation().RotateVector(
				bIsSideView ? FVector(0.f, 1.5f, 0.12f) : FVector(1.2f, 1.05f, 0.55f)) * Size;
		}
	}
	M_Camera->SetActorLocationAndRotation(LookAt + Offset, (-Offset).Rotation());
	// The game's own camera takes the view back; it is handed over again every frame.
	M_PlayerController->SetViewTarget(M_Camera.Get());
	if (bIsGallery)
	{
		// The camera stands still for a moment first, so nothing from the last picture is left in the frame.
		const bool bIsAimed = FMath::Fmod(GetSecondsInStep(), SecondsPerGalleryShot) > GalleryAimSeconds;
		if (bM_TakesShots && M_Step == ERunningGearTestStep::Driving && bIsAimed && GalleryShot == M_NumShots
			&& GetSecondsInStep() > GalleryWarmUpShots * SecondsPerGalleryShot
			&& M_NumShots < M_Tanks.Num() * ShotsPerTank)
		{
			TakeShot(World);
		}
		return;
	}
	if (bM_TakesShots && World.GetTimeSeconds() >= M_NextShotSeconds)
	{
		TakeShot(World);
	}
}

void URunningGearTestSubsystem::TakeShot(const UWorld& World)
{
	M_NextShotSeconds = World.GetTimeSeconds() + RunningGearTestPrivate::SecondsBetweenShots;
	const FString FileName = FPaths::ProjectSavedDir() / TEXT("RunningGear/shots") / FString::Printf(
		TEXT("%s_%03d.png"), *M_ShotName, M_NumShots++);
	FScreenshotRequest::RequestScreenshot(FileName, false, false);
}

void URunningGearTestSubsystem::TakeWheelVideoFrame()
{
	if (M_WheelVideoDir.IsEmpty() || M_LegIndex != 0 || GetSecondsInStep() < RunningGearTestPrivate::WheelVideoStartSeconds ||
		not M_Camera.IsValid() || M_Tanks.Num() != 1 || not M_Tanks[0].Tank.IsValid())
	{
		return;
	}
	const FString FileName = M_WheelVideoDir / FString::Printf(TEXT("frame_%04d.png"), M_WheelVideoFrames++);
	FScreenshotRequest::RequestScreenshot(FileName, false, false);
}

#else

void URunningGearTestSubsystem::OnWorldBeginPlay(UWorld& InWorld) { Super::OnWorldBeginPlay(InWorld); }
void URunningGearTestSubsystem::Deinitialize() { Super::Deinitialize(); }
void URunningGearTestSubsystem::Tick(float DeltaTime) { Super::Tick(DeltaTime); }

#endif // RTS_WITH_MAP_TESTS
