// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RunningGearNetTestSubsystem.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/NetConnection.h"
#include "Engine/NetDriver.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/Units/Tanks/TrackedTank/RunningGear/TrackSuspensionComponent.h"
#include "RTS_Survival/Units/Tanks/TrackedTank/TrackedTankMaster.h"
#include "UnrealClient.h"

#endif

DEFINE_LOG_CATEGORY_STATIC(LogRTSRunningGearNet, Log, All);

namespace RunningGearNetTestPrivate
{
	const TCHAR* const TestSwitch = TEXT("RunningGearNetTest");
	// The guest loads the map and builds its units before the host adds tanks.
	constexpr double SecondsAfterJoin = 15.0;
	constexpr double SecondsPerLeg = 28.0;
	// Standing tanks count too: the first order comes this long after they were spawned.
	constexpr double SecondsBeforeFirstOrder = 6.0;
	constexpr double SecondsBetweenSamples = 0.25;
	constexpr float LaneSpacing = 2500.f;
	constexpr float DriveDistance = 11000.f;
	constexpr float SpawnHeight = 40.f;
	constexpr float GroundTraceHalfHeight = 20000.f;
	constexpr float StopTolerance = 0.1f;
	constexpr double SecondsBetweenShots = 1.0;
	constexpr double SecondsPerFollowedTank = 8.0;
	constexpr float CameraSide = 620.f;
	constexpr float CameraHeight = 110.f;
	constexpr float MovingSpeed = 100.f;
}

bool URunningGearNetTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
#if RTS_WITH_MAP_TESTS
	const UWorld* const OuterWorld = Cast<UWorld>(Outer);
	return IsValid(OuterWorld) && OuterWorld->IsGameWorld()
		&& FParse::Param(FCommandLine::Get(), RunningGearNetTestPrivate::TestSwitch);
#else
	return false;
#endif
}

TStatId URunningGearNetTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(URunningGearNetTestSubsystem, STATGROUP_Tickables);
}

#if RTS_WITH_MAP_TESTS

void URunningGearNetTestSubsystem::Tick(const float DeltaTime)
{
	Super::Tick(DeltaTime);
	UWorld* const World = GetWorld();
	if (not IsValid(World) || World->GetNetDriver() == nullptr)
	{
		return;
	}
	const double NowSeconds = World->GetTimeSeconds();
	const bool bIsHost = World->GetNetMode() != NM_Client;
	if (bIsHost)
	{
		TickHost(*World, NowSeconds);
	}
	else
	{
		TickGuest(*World, NowSeconds);
	}
	if (NowSeconds >= M_NextSampleSeconds)
	{
		M_NextSampleSeconds = NowSeconds + RunningGearNetTestPrivate::SecondsBetweenSamples;
		LogTanks(*World, bIsHost);
	}
}

void URunningGearNetTestSubsystem::TickHost(UWorld& World, const double NowSeconds)
{
	using namespace RunningGearNetTestPrivate;
	if (M_GuestReadySeconds < 0.0)
	{
		const TArray<TObjectPtr<UNetConnection>>& Guests = World.GetNetDriver()->ClientConnections;
		if (not Guests.IsEmpty() && IsValid(Guests[0]) && IsValid(Guests[0]->PlayerController))
		{
			M_GuestReadySeconds = NowSeconds;
		}
		return;
	}
	if (NowSeconds < M_GuestReadySeconds + SecondsAfterJoin)
	{
		return;
	}
	if (M_Homes.IsEmpty())
	{
		SpawnTanks(World);
		M_NextOrderSeconds = NowSeconds + SecondsBeforeFirstOrder;
		return;
	}
	if (NowSeconds >= M_NextOrderSeconds)
	{
		M_NextOrderSeconds = NowSeconds + SecondsPerLeg;
		OrderTanks(World);
	}
}

void URunningGearNetTestSubsystem::TickGuest(UWorld& World, const double NowSeconds)
{
	using namespace RunningGearNetTestPrivate;
	TArray<const ATrackedTankMaster*> MovingTanks;
	for (TActorIterator<ATrackedTankMaster> Tank(&World); Tank; ++Tank)
	{
		if (Tank->GetVelocity().Size() > MovingSpeed && Tank->FindComponentByClass<UTrackSuspensionComponent>())
		{
			MovingTanks.Add(*Tank);
		}
	}
	APlayerController* const PlayerController = World.GetFirstPlayerController();
	if (MovingTanks.IsEmpty() || not IsValid(PlayerController))
	{
		return;
	}
	if (not bM_HasDumpedStats)
	{
		bM_HasDumpedStats = true;
		GEngine->Exec(&World, TEXT("stat dumpave -num=300 -ms=0.0"));
	}
	if (not FParse::Param(FCommandLine::Get(), TEXT("RGShots")))
	{
		return;
	}
	if (not M_Camera.IsValid())
	{
		M_Camera = World.SpawnActor<ACameraActor>();
		M_Camera->GetCameraComponent()->bConstrainAspectRatio = false;
	}
	const ATrackedTankMaster& Tank =
		*MovingTanks[FMath::FloorToInt32(NowSeconds / SecondsPerFollowedTank) % MovingTanks.Num()];
	const FVector LookAt = Tank.GetActorLocation() + FVector(0.f, 0.f, 70.f);
	const FVector Offset(Tank.GetActorForwardVector().X * CameraSide * 0.35f, CameraSide, CameraHeight);
	M_Camera->SetActorLocationAndRotation(LookAt + Offset, (-Offset).Rotation());
	PlayerController->SetViewTarget(M_Camera.Get());
	if (NowSeconds >= M_NextShotSeconds)
	{
		M_NextShotSeconds = NowSeconds + SecondsBetweenShots;
		FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("RunningGear/guest_shots") /
			FString::Printf(TEXT("guest_%03d.png"), M_NumShots++), false, false);
	}
}

void URunningGearNetTestSubsystem::SpawnTanks(UWorld& World)
{
	using namespace RunningGearNetTestPrivate;
	const TCHAR* const CommandLine = FCommandLine::Get();
	FString UnitPath;
	FParse::Value(CommandLine, TEXT("RGUnit="), UnitPath);
	UClass* const TankClass = LoadClass<ATrackedTankMaster>(nullptr, *UnitPath);
	int32 NumTanks = 6;
	FParse::Value(CommandLine, TEXT("RGCount="), NumTanks);
	float MiddleX = 0.f;
	float MiddleY = 0.f;
	FParse::Value(CommandLine, TEXT("RGX="), MiddleX);
	FParse::Value(CommandLine, TEXT("RGY="), MiddleY);
	int32 NumSpawned = 0;
	for (int32 TankIndex = 0; TankIndex < NumTanks; ++TankIndex)
	{
		const FVector Home(
			MiddleX - DriveDistance * 0.5f, MiddleY + (TankIndex - (NumTanks - 1) * 0.5f) * LaneSpacing, 0.f);
		FHitResult Ground;
		// Also without ground, so that a wrong place ends in one try.
		M_Homes.Add(Home);
		M_Tanks.Add(nullptr);
		if (not IsValid(TankClass) || not TryGetGround(World, Home, Ground))
		{
			continue;
		}
		FActorSpawnParameters SpawnParameters;
		SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		M_Tanks.Last() = World.SpawnActor<ATrackedTankMaster>(
			TankClass,
			Ground.ImpactPoint + FVector(0.f, 0.f, SpawnHeight),
			FRotationMatrix::MakeFromZX(Ground.ImpactNormal, FVector::ForwardVector).Rotator(),
			SpawnParameters);
		NumSpawned += M_Tanks.Last().IsValid() ? 1 : 0;
	}
	UE_LOG(LogRTSRunningGearNet, Display, TEXT("RTS_RUNNING_GEAR net spawned=%d of %d"), NumSpawned, NumTanks);
}

void URunningGearNetTestSubsystem::OrderTanks(UWorld& World)
{
	const bool bIsWayOut = M_NumLegs++ % 2 == 0;
	for (int32 TankIndex = 0; TankIndex < M_Tanks.Num(); ++TankIndex)
	{
		FHitResult Ground;
		const FVector Goal = M_Homes[TankIndex] +
			FVector(bIsWayOut ? RunningGearNetTestPrivate::DriveDistance : 0.f, 0.f, 0.f);
		if (M_Tanks[TankIndex].IsValid() && TryGetGround(World, Goal, Ground))
		{
			M_Tanks[TankIndex]->MoveToLocation(Ground.ImpactPoint, true, FRotator::ZeroRotator, false);
		}
	}
	UE_LOG(LogRTSRunningGearNet, Display, TEXT("RTS_RUNNING_GEAR net leg=%d"), M_NumLegs);
}

void URunningGearNetTestSubsystem::LogTanks(UWorld& World, const bool bIsHost) const
{
	for (TActorIterator<ATrackedTankMaster> Tank(&World); Tank; ++Tank)
	{
		if (Tank->IsHidden())
		{
			continue;
		}
		// All zero for a tank without live tracks; it is logged to compare how high it stands.
		const FRunningGearGroundFit Fit = MeasureGroundFit(World, **Tank);
		const FVector Location = Tank->GetActorLocation();
		FHitResult Ground;
		TryGetGround(World, Location, Ground);
		const FRotator Rotation = Tank->GetActorRotation();
		UE_LOG(LogRTSRunningGearNet, Display,
		       TEXT("RTS_RUNNING_GEAR net side=%s x=%.0f y=%.0f z=%.1f yaw=%.1f pitch=%.2f roll=%.2f speed=%.0f ")
		       TEXT("gap=%.2f worst=%.2f at_stop=%d wheels=%d over_ground=%.1f"),
		       bIsHost ? TEXT("host") : TEXT("guest"), Location.X, Location.Y, Location.Z, Rotation.Yaw,
		       Rotation.Pitch, Rotation.Roll, Tank->GetVelocity().Size(), Fit.MeanGap, Fit.WorstGap,
		       Fit.NumWheelsAtStop, Fit.NumWheels, Location.Z - Ground.ImpactPoint.Z);
	}
}

bool URunningGearNetTestSubsystem::TryGetGround(const UWorld& World, const FVector& Location, FHitResult& OutGround)
{
	const FVector TraceOffset(0.f, 0.f, RunningGearNetTestPrivate::GroundTraceHalfHeight);
	return World.LineTraceSingleByChannel(
		OutGround, Location + TraceOffset, Location - TraceOffset, COLLISION_TRACE_LANDSCAPE);
}

FRunningGearGroundFit URunningGearNetTestSubsystem::MeasureGroundFit(
	const UWorld& World,
	const ATrackedTankMaster& Tank)
{
	FRunningGearGroundFit Fit;
	const USkeletalMeshComponent* const Mesh = Tank.GetTankMesh();
	const UTrackSuspensionComponent* const Suspension = Tank.FindComponentByClass<UTrackSuspensionComponent>();
	const USkeletalMesh* const SkeletalMesh = IsValid(Mesh) ? Mesh->GetSkeletalMeshAsset() : nullptr;
	if (not IsValid(SkeletalMesh) || not IsValid(Suspension))
	{
		return Fit;
	}
	const FTrackRunningGearLayout& Layout = Suspension->GetLayout();
	TArray<FTrackGroundSample> Samples;
	Suspension->CopyGroundSamples(Samples);
	const FTransform MeshTransform = Mesh->GetComponentTransform();
	const FVector Up = MeshTransform.GetRotation().GetUpVector();
	for (int32 SampleIndex = 0; SampleIndex < Layout.GetNumGroundAxles() * 2; ++SampleIndex)
	{
		const int32 AxleIndex = SampleIndex % Layout.GetNumGroundAxles();
		const FTrackAxle& Axle = Layout.Axles[AxleIndex];
		const FName Bone = SampleIndex < Layout.GetNumGroundAxles() ? Axle.LeftBone : Axle.RightBone;
		if (not Layout.GetIsSprung(AxleIndex) || SkeletalMesh->GetRefSkeleton().FindBoneIndex(Bone) == INDEX_NONE)
		{
			continue;
		}
		const FVector Contact = MeshTransform.TransformPosition(
			SkeletalMesh->GetComposedRefPoseMatrix(Bone).GetOrigin()) - Up * Layout.GetAxleToGround(AxleIndex);
		// The same as the anim instance does with the samples, so a headless game measures it too.
		const float Drawn = Samples.IsValidIndex(SampleIndex) && Samples[SampleIndex].bHasGround
			? FMath::Clamp(FTrackSuspensionSolver::GetDeflection(Contact, Up, Samples[SampleIndex]),
			               -Layout.MaxDroop, Layout.MaxCompression)
			: 0.f;
		FHitResult Ground;
		if (not TryGetGround(World, Contact + Up * Drawn, Ground))
		{
			continue;
		}
		const double Gap = FMath::Abs((Contact + Up * Drawn).Z - Ground.ImpactPoint.Z);
		Fit.MeanGap += Gap;
		Fit.WorstGap = FMath::Max(Fit.WorstGap, Gap);
		Fit.NumWheelsAtStop += Drawn <= -Layout.MaxDroop + RunningGearNetTestPrivate::StopTolerance ||
			Drawn >= Layout.MaxCompression - RunningGearNetTestPrivate::StopTolerance ? 1 : 0;
		++Fit.NumWheels;
	}
	Fit.MeanGap /= FMath::Max(1, Fit.NumWheels);
	return Fit;
}

#else

void URunningGearNetTestSubsystem::Tick(float DeltaTime) { Super::Tick(DeltaTime); }

#endif // RTS_WITH_MAP_TESTS
