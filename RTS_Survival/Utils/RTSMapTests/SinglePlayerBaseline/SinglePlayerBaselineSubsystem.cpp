// Copyright (C) Bas Blokzijl - All rights reserved.

#include "SinglePlayerBaselineSubsystem.h"

#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

#if RTS_WITH_MAP_TESTS
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/Pawn.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "Misc/App.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "ProfilingDebugging/CsvProfiler.h"
#include "RenderTimer.h"
#include "RHI.h"
#include "RTS_Survival/Missions/MissionClasses/MissionBase/MissionBase.h"
#include "RTS_Survival/Missions/MissionManager/MissionManager.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/RTSComponents/RTSOptimizer/RTSOptimizer.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"
#include "UObject/UObjectIterator.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSSpBaseline, Log, All);
#endif

namespace SinglePlayerBaselinePrivate
{
	const TCHAR* const BaselineSwitch = TEXT("RTSSpBaseline");
#if RTS_WITH_MAP_TESTS
	const TCHAR* const DirectorySwitch = TEXT("RTSSpBaselineDir=");
	const TCHAR* const WindowSwitch = TEXT("RTSSpBaselineWindow=");
	// World X and Y the camera looks at for the whole run, e.g. -RTSSpBaselineCameraX=50000 -RTSSpBaselineCameraY=6600.
	const TCHAR* const CameraXSwitch = TEXT("RTSSpBaselineCameraX=");
	const TCHAR* const CameraYSwitch = TEXT("RTSSpBaselineCameraY=");
	constexpr float CameraGroundTraceHalfHeight = 200000.f;
	const TCHAR* const CsvProfileSwitch = TEXT("RTSSpBaselineCsvProfile");
	const TCHAR* const WindowsFileName = TEXT("sp_baseline_windows.csv");
	const TCHAR* const MissionsFileName = TEXT("sp_baseline_missions.txt");
	constexpr float HitchMs = 50.f;
	constexpr float BigHitchMs = 100.f;
	constexpr double WeaponGatherSeconds = 3.0;
	// Frames of the level start-up are not the game: recording starts this long after BeginPlay.
	constexpr float StartDelayGameSeconds = 5.f;

	float Percentile(TArray<float>& SortedValues, const float Share)
	{
		if (SortedValues.IsEmpty())
		{
			return 0.f;
		}
		const int32 Index = FMath::Clamp(FMath::FloorToInt32(Share * SortedValues.Num()), 0, SortedValues.Num() - 1);
		return SortedValues[Index];
	}

	FString DescribeSeries(TArray<float>& Values)
	{
		Values.Sort();
		float Sum = 0.f;
		for (const float Value : Values)
		{
			Sum += Value;
		}
		const float Average = Values.IsEmpty() ? 0.f : Sum / Values.Num();
		return FString::Printf(TEXT("%.3f,%.3f,%.3f,%.3f,%.3f"), Average, Percentile(Values, 0.5f),
		                       Percentile(Values, 0.95f), Percentile(Values, 0.99f),
		                       Values.IsEmpty() ? 0.f : Values.Last());
	}

	int32 CountAbove(const TArray<float>& Values, const float Limit)
	{
		int32 Count = 0;
		for (const float Value : Values)
		{
			Count += Value > Limit ? 1 : 0;
		}
		return Count;
	}
#endif
}

#if RTS_WITH_MAP_TESTS
/**
 * @brief How many units the optimizer treats as on screen, and where the local camera is: two runs that differ in
 * frame time with the same numbers here differ because of the machine, not because of what the game simulates.
 */
static FString DescribeOptimizersAndCamera(const UWorld& World)
{
	int32 Optimizers = 0;
	int32 OptimizersInFov = 0;
	for (TObjectIterator<URTSOptimizer> It; It; ++It)
	{
		if (It->GetWorld() != &World)
		{
			continue;
		}
		++Optimizers;
		OptimizersInFov += It->GetIsInFOV() ? 1 : 0;
	}
	FVector CameraLocation = FVector::ZeroVector;
	FRotator CameraRotation = FRotator::ZeroRotator;
	float CameraFov = 0.f;
	const APlayerController* const FirstController = World.GetFirstPlayerController();
	if (IsValid(FirstController) && IsValid(FirstController->PlayerCameraManager))
	{
		FirstController->GetPlayerViewPoint(CameraLocation, CameraRotation);
		CameraFov = FirstController->PlayerCameraManager->GetFOVAngle();
	}
	return FString::Printf(TEXT(",%d,%d,%.0f,%.0f,%.0f,%.1f,%.1f,%.1f"), Optimizers, OptimizersInFov,
	                       CameraLocation.X, CameraLocation.Y, CameraLocation.Z, CameraRotation.Pitch,
	                       CameraRotation.Yaw, CameraFov);
}
#endif

bool USinglePlayerBaselineSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
#if RTS_WITH_MAP_TESTS
	const UWorld* const OuterWorld = Cast<UWorld>(Outer);
	return IsValid(OuterWorld) && OuterWorld->IsGameWorld()
		&& FParse::Param(FCommandLine::Get(), SinglePlayerBaselinePrivate::BaselineSwitch);
#else
	return false;
#endif
}

TStatId USinglePlayerBaselineSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(USinglePlayerBaselineSubsystem, STATGROUP_Tickables);
}

#if !RTS_WITH_MAP_TESTS

void USinglePlayerBaselineSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
}

void USinglePlayerBaselineSubsystem::Deinitialize()
{
	Super::Deinitialize();
}

void USinglePlayerBaselineSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
}

#else

void USinglePlayerBaselineSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	using namespace SinglePlayerBaselinePrivate;
	Super::OnWorldBeginPlay(InWorld);
	if (not FParse::Value(FCommandLine::Get(), DirectorySwitch, M_OutputDirectory))
	{
		M_OutputDirectory = FPaths::ProjectSavedDir() / TEXT("SinglePlayerBaseline");
	}
	FParse::Value(FCommandLine::Get(), WindowSwitch, M_WindowGameSeconds);
	M_WindowGameSeconds = FMath::Max(1.f, M_WindowGameSeconds);
	float PinnedCameraX = 0.f;
	float PinnedCameraY = 0.f;
	bM_HasPinnedCameraFocus = FParse::Value(FCommandLine::Get(), CameraXSwitch, PinnedCameraX)
		&& FParse::Value(FCommandLine::Get(), CameraYSwitch, PinnedCameraY);
	M_PinnedCameraFocus = FVector2D(PinnedCameraX, PinnedCameraY);
	IFileManager::Get().MakeDirectory(*M_OutputDirectory, true);
	UE_LOG(LogRTSSpBaseline, Display, TEXT("RTS_SPB world_begin map=%s dir=%s window_s=%.0f"), *InWorld.GetMapName(),
	       *M_OutputDirectory, M_WindowGameSeconds);
}

void USinglePlayerBaselineSubsystem::Deinitialize()
{
	WriteResult();
	if (UWorld* const World = GetWorld())
	{
		World->RemoveOnActorSpawnedHandler(M_SpawnedHandle);
		World->RemoveOnActorDestroyedHandler(M_DestroyedHandle);
	}
	Super::Deinitialize();
}

void USinglePlayerBaselineSubsystem::PinCamera(UWorld& World)
{
	if (not bM_HasPinnedCameraFocus)
	{
		return;
	}
	const ACPPController* const Controller = FRTS_Statics::GetRTSController(&World);
	if (not IsValid(Controller))
	{
		return;
	}
	// The camera pivot sits on the ground; without ground under the spot it stays at height zero.
	FVector Focus(M_PinnedCameraFocus.X, M_PinnedCameraFocus.Y, M_PinnedCameraGroundZ);
	if (not bM_HasPinnedCameraGroundZ)
	{
		FHitResult GroundHit;
		const FVector TraceOffset(0.0, 0.0, SinglePlayerBaselinePrivate::CameraGroundTraceHalfHeight);
		if (World.LineTraceSingleByChannel(GroundHit, Focus + TraceOffset, Focus - TraceOffset, ECC_WorldStatic))
		{
			M_PinnedCameraGroundZ = GroundHit.ImpactPoint.Z;
			Focus.Z = M_PinnedCameraGroundZ;
		}
		bM_HasPinnedCameraGroundZ = true;
	}
	Controller->FocusCameraOnLocation(Focus);
}

void USinglePlayerBaselineSubsystem::Tick(const float DeltaTime)
{
	Super::Tick(DeltaTime);
	UWorld* const World = GetWorld();
	if (not IsValid(World) || not World->HasBegunPlay())
	{
		return;
	}
	if (not bM_HasStarted)
	{
		if (World->GetTimeSeconds() < SinglePlayerBaselinePrivate::StartDelayGameSeconds)
		{
			return;
		}
		StartRecording(*World);
	}
	// Every frame: missions move the camera (start location, camera tours) and would change what is in view.
	PinCamera(*World);
	RecordFrame(*World, DeltaTime);
	CountShots(*World, FPlatformTime::Seconds());
	if (World->GetTimeSeconds() - M_GameSecondsAtWindowStart >= M_WindowGameSeconds)
	{
		NoteMissions(*World);
		WriteWindowRow(*World);
	}
}

void USinglePlayerBaselineSubsystem::StartRecording(UWorld& World)
{
	using namespace SinglePlayerBaselinePrivate;
	bM_HasStarted = true;
	M_RealSecondsAtStart = FPlatformTime::Seconds();
	M_RealSecondsAtWindowStart = M_RealSecondsAtStart;
	M_GameSecondsAtWindowStart = World.GetTimeSeconds();
	M_SpawnedHandle = World.AddOnActorSpawnedHandler(
		FOnActorSpawned::FDelegate::CreateUObject(this, &USinglePlayerBaselineSubsystem::OnActorSpawned));
	M_DestroyedHandle = World.AddOnActorDestroyedHandler(
		FOnActorDestroyed::FDelegate::CreateUObject(this, &USinglePlayerBaselineSubsystem::OnActorDestroyed));
	const FString Header =
		TEXT("window,game_t,real_t,frames,paused_frames,")
		TEXT("frame_avg,frame_p50,frame_p95,frame_p99,frame_max,")
		TEXT("gt_avg,gt_p50,gt_p95,gt_p99,gt_max,")
		TEXT("rt_avg,rt_p50,rt_p95,rt_p99,rt_max,")
		TEXT("gpu_avg,gpu_p50,gpu_p95,gpu_p99,gpu_max,")
		TEXT("hitches_50,hitches_100,")
		TEXT("pawns_p1,pawns_p2,pawns_other,soldiers_p1,soldiers_p2,soldiers_other,")
		TEXT("structures_p1,structures_p2,structures_other,")
		TEXT("spawned_p1,spawned_p2,spawned_other,destroyed_p1,destroyed_p2,destroyed_other,")
		TEXT("shots,weapons,actors,active_missions,net_mode,player_controllers,")
		TEXT("optimizers,optimizers_in_fov,cam_x,cam_y,cam_z,cam_pitch,cam_yaw,cam_fov\n");
	FFileHelper::SaveStringToFile(Header, *(M_OutputDirectory / WindowsFileName),
	                              FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
#if CSV_PROFILER
	if (FParse::Param(FCommandLine::Get(), CsvProfileSwitch))
	{
		FCsvProfiler::Get()->BeginCapture(-1, M_OutputDirectory, TEXT("sp_baseline_profile.csv"));
	}
#endif
	UE_LOG(LogRTSSpBaseline, Display, TEXT("RTS_SPB recording_started game_t=%.1f"), World.GetTimeSeconds());
}

void USinglePlayerBaselineSubsystem::RecordFrame(const UWorld& World, const float DeltaTime)
{
	if (World.IsPaused())
	{
		// A paused frame (tutorial take-over, mission end) is not the game's load.
		++M_PausedFrames;
		return;
	}
	++M_TotalFrames;
	M_FrameMs.Add(static_cast<float>(FApp::GetDeltaTime() * 1000.0));
	M_GameThreadMs.Add(FPlatformTime::ToMilliseconds(GGameThreadTime));
	M_RenderThreadMs.Add(FPlatformTime::ToMilliseconds(GRenderThreadTime));
	M_GpuMs.Add(FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles()));
}

void USinglePlayerBaselineSubsystem::CountShots(const UWorld& World, const double NowRealSeconds)
{
	if (NowRealSeconds - M_LastWeaponGatherRealSeconds > SinglePlayerBaselinePrivate::WeaponGatherSeconds)
	{
		M_LastWeaponGatherRealSeconds = NowRealSeconds;
		M_Weapons.RemoveAllSwap([](const FWeaponTrack& Track) { return not Track.Weapon.IsValid(); });
		for (TObjectIterator<UWeaponState> It; It; ++It)
		{
			UWeaponState* const Weapon = *It;
			if (not IsValid(Weapon) || Weapon->HasAnyFlags(RF_ClassDefaultObject | RF_ArchetypeObject)
				|| Weapon->GetWorld() != &World || M_KnownWeapons.Contains(Weapon))
			{
				continue;
			}
			M_KnownWeapons.Add(Weapon);
			M_Weapons.Add({Weapon, Weapon->GetCurrentMagCapacity()});
		}
	}
	for (FWeaponTrack& Track : M_Weapons)
	{
		const UWeaponState* const Weapon = Track.Weapon.Get();
		if (Weapon == nullptr)
		{
			continue;
		}
		// A magazine that went down fired that many rounds; one that went up was reloaded.
		const int32 Mag = Weapon->GetCurrentMagCapacity();
		M_Shots += FMath::Max(0, Track.LastMag - Mag);
		Track.LastMag = Mag;
	}
}

void USinglePlayerBaselineSubsystem::NoteMissions(const UWorld& World)
{
	const AMissionManager* const MissionManager = FRTS_Statics::GetGameMissionManager(&World);
	if (not IsValid(MissionManager))
	{
		return;
	}
	for (const UMissionBase* const Mission : MissionManager->GetActiveMissions())
	{
		if (IsValid(Mission))
		{
			M_MissionsSeen.AddUnique(Mission->GetClass()->GetName());
		}
	}
}

void USinglePlayerBaselineSubsystem::WriteWindowRow(UWorld& World)
{
	using namespace SinglePlayerBaselinePrivate;
	int32 Pawns[3] = {0, 0, 0};
	int32 Soldiers[3] = {0, 0, 0};
	int32 Structures[3] = {0, 0, 0};
	int32 Actors = 0;
	for (TActorIterator<AActor> It(&World); It; ++It)
	{
		++Actors;
		const int32 Slot = GetOwnerSlot(*It);
		if (Slot < 0)
		{
			continue;
		}
		if (It->IsA(ACharacter::StaticClass()))
		{
			++Soldiers[Slot];
		}
		else if (It->IsA(APawn::StaticClass()))
		{
			++Pawns[Slot];
		}
		else
		{
			++Structures[Slot];
		}
	}
	int32 PlayerControllers = 0;
	for (FConstPlayerControllerIterator It = World.GetPlayerControllerIterator(); It; ++It)
	{
		++PlayerControllers;
	}
	M_MaxPlayerControllers = FMath::Max(M_MaxPlayerControllers, PlayerControllers);
	const ENetMode NetMode = World.GetNetMode();
	bM_WasEverNotStandalone |= NetMode != NM_Standalone || World.GetNetDriver() != nullptr;

	const AMissionManager* const MissionManager = FRTS_Statics::GetGameMissionManager(&World);
	const int32 ActiveMissions = IsValid(MissionManager) ? MissionManager->GetActiveMissions().Num() : -1;
	const int32 Hitches = CountAbove(M_FrameMs, HitchMs);
	const int32 BigHitches = CountAbove(M_FrameMs, BigHitchMs);
	const int32 Frames = M_FrameMs.Num();

	FString Row = FString::Printf(TEXT("%d,%.1f,%.1f,%d,%d,"), M_WindowIndex, World.GetTimeSeconds(),
	                              FPlatformTime::Seconds() - M_RealSecondsAtStart, Frames, M_PausedFrames);
	Row += DescribeSeries(M_FrameMs) + TEXT(",") + DescribeSeries(M_GameThreadMs) + TEXT(",")
		+ DescribeSeries(M_RenderThreadMs) + TEXT(",") + DescribeSeries(M_GpuMs);
	Row += FString::Printf(TEXT(",%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d"),
	                       Hitches, BigHitches, Pawns[0], Pawns[1], Pawns[2], Soldiers[0], Soldiers[1], Soldiers[2],
	                       Structures[0], Structures[1], Structures[2], M_Spawned[0], M_Spawned[1], M_Spawned[2],
	                       M_Destroyed[0], M_Destroyed[1], M_Destroyed[2], M_Shots, M_Weapons.Num(), Actors,
	                       ActiveMissions, static_cast<int32>(NetMode), PlayerControllers);
	Row += DescribeOptimizersAndCamera(World) + TEXT("\n");
	FFileHelper::SaveStringToFile(Row, *(M_OutputDirectory / WindowsFileName),
	                              FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM, &IFileManager::Get(),
	                              FILEWRITE_Append);

	for (int32 Slot = 0; Slot < 3; ++Slot)
	{
		M_TotalSpawned[Slot] += M_Spawned[Slot];
		M_TotalDestroyed[Slot] += M_Destroyed[Slot];
		M_Spawned[Slot] = 0;
		M_Destroyed[Slot] = 0;
	}
	M_TotalShots += M_Shots;
	M_Shots = 0;
	M_PausedFrames = 0;
	M_FrameMs.Reset();
	M_GameThreadMs.Reset();
	M_RenderThreadMs.Reset();
	M_GpuMs.Reset();
	++M_WindowIndex;
	M_GameSecondsAtWindowStart = World.GetTimeSeconds();
	M_RealSecondsAtWindowStart = FPlatformTime::Seconds();
}

void USinglePlayerBaselineSubsystem::WriteResult()
{
	using namespace SinglePlayerBaselinePrivate;
	if (bM_HasWrittenResult || not bM_HasStarted)
	{
		return;
	}
	bM_HasWrittenResult = true;
#if CSV_PROFILER
	if (FCsvProfiler::Get()->IsCapturing())
	{
		FCsvProfiler::Get()->EndCapture();
	}
#endif
	FFileHelper::SaveStringToFile(FString::Join(M_MissionsSeen, TEXT("\n")) + TEXT("\n"),
	                              *(M_OutputDirectory / MissionsFileName),
	                              FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	TArray<FString> Reasons;
	if (bM_WasEverNotStandalone)
	{
		Reasons.Add(TEXT("not_standalone"));
	}
	if (M_MaxPlayerControllers != 1)
	{
		Reasons.Add(FString::Printf(TEXT("player_controllers_%d"), M_MaxPlayerControllers));
	}
	if (M_WindowIndex == 0)
	{
		Reasons.Add(TEXT("no_windows"));
	}
	UE_LOG(LogRTSSpBaseline, Display,
	       TEXT("RTS_SPB RESULT %s reasons=%s windows=%d frames=%d shots=%d spawned=%d/%d/%d destroyed=%d/%d/%d ")
	       TEXT("missions_seen=%d"),
	       Reasons.IsEmpty() ? TEXT("PASS") : TEXT("FAIL"),
	       Reasons.IsEmpty() ? TEXT("none") : *FString::Join(Reasons, TEXT(";")), M_WindowIndex, M_TotalFrames,
	       M_TotalShots, M_TotalSpawned[0], M_TotalSpawned[1], M_TotalSpawned[2], M_TotalDestroyed[0],
	       M_TotalDestroyed[1], M_TotalDestroyed[2], M_MissionsSeen.Num());
}

void USinglePlayerBaselineSubsystem::OnActorSpawned(AActor* Actor)
{
	// The owner is set after the spawn; it is read one tick later.
	const UWorld* const World = GetWorld();
	if (not IsValid(World) || not IsValid(Actor))
	{
		return;
	}
	TWeakObjectPtr<USinglePlayerBaselineSubsystem> WeakThis(this);
	TWeakObjectPtr<AActor> WeakActor(Actor);
	World->GetTimerManager().SetTimerForNextTick([WeakThis, WeakActor]()
	{
		USinglePlayerBaselineSubsystem* const Subsystem = WeakThis.Get();
		const int32 Slot = GetOwnerSlot(WeakActor.Get());
		if (Subsystem != nullptr && Slot >= 0)
		{
			++Subsystem->M_Spawned[Slot];
		}
	});
}

void USinglePlayerBaselineSubsystem::OnActorDestroyed(AActor* Actor)
{
	const int32 Slot = GetOwnerSlot(Actor);
	if (Slot >= 0)
	{
		++M_Destroyed[Slot];
	}
}

int32 USinglePlayerBaselineSubsystem::GetOwnerSlot(const AActor* Actor)
{
	if (Actor == nullptr)
	{
		return -1;
	}
	const URTSComponent* const RTSComponent = Actor->FindComponentByClass<URTSComponent>();
	if (RTSComponent == nullptr)
	{
		return -1;
	}
	const uint8 OwningPlayer = RTSComponent->GetOwningPlayer();
	return OwningPlayer == 1 ? 0 : (OwningPlayer == 2 ? 1 : 2);
}

#endif
