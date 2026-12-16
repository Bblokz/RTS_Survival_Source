// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#include "SinglePlayerBaselineSubsystem.generated.h"

class UWeaponState;

/**
 * @brief Records how a single-player map runs so that a later build can be compared with it: frame, game-thread,
 * render-thread and GPU time per window, hitches, unit counts per owner, spawns and deaths, shots, active missions,
 * and whether the world is still a plain standalone game with one player controller.
 * Launch beside a driver that plays the map (-RTSSoak, or -RTSMapSmokeTest with -RTSMissionChainAudit):
 * -RTSSpBaseline [-RTSSpBaselineDir=<dir>] [-RTSSpBaselineWindow=<game seconds, default 10>] [-RTSSpBaselineCsvProfile].
 * Writes sp_baseline_windows.csv, sp_baseline_missions.txt and a RTS_SPB RESULT line; compare two runs with
 * Source/Tools/SinglePlayerBaseline/compare_sp_baseline.py.
 * Map tests only: the body compiles to nothing without RTS_WITH_MAP_TESTS.
 */
UCLASS()
class RTS_SURVIVAL_API USinglePlayerBaselineSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }
	virtual bool IsTickableInEditor() const override { return false; }

#if RTS_WITH_MAP_TESTS

private:
	struct FWeaponTrack
	{
		TWeakObjectPtr<UWeaponState> Weapon;
		int32 LastMag = 0;
	};

	FString M_OutputDirectory;
	float M_WindowGameSeconds = 10.f;
	// Where the local camera is held for the whole run, so every run shows the same part of the map.
	FVector2D M_PinnedCameraFocus = FVector2D::ZeroVector;
	bool bM_HasPinnedCameraFocus = false;
	// Ground height under the pinned spot, traced once.
	float M_PinnedCameraGroundZ = 0.f;
	bool bM_HasPinnedCameraGroundZ = false;
	bool bM_HasStarted = false;
	bool bM_HasWrittenResult = false;
	double M_RealSecondsAtStart = 0.0;
	float M_GameSecondsAtWindowStart = 0.f;
	double M_RealSecondsAtWindowStart = 0.0;
	double M_LastWeaponGatherRealSeconds = 0.0;
	int32 M_WindowIndex = 0;

	// One entry per frame of the running window, in milliseconds.
	TArray<float> M_FrameMs;
	TArray<float> M_GameThreadMs;
	TArray<float> M_RenderThreadMs;
	TArray<float> M_GpuMs;
	int32 M_PausedFrames = 0;

	// Counted over the running window.
	int32 M_Spawned[3] = {0, 0, 0};
	int32 M_Destroyed[3] = {0, 0, 0};
	int32 M_Shots = 0;

	// Whole run.
	int32 M_TotalFrames = 0;
	int32 M_TotalShots = 0;
	int32 M_TotalSpawned[3] = {0, 0, 0};
	int32 M_TotalDestroyed[3] = {0, 0, 0};
	int32 M_MaxPlayerControllers = 0;
	bool bM_WasEverNotStandalone = false;
	TArray<FString> M_MissionsSeen;

	TArray<FWeaponTrack> M_Weapons;
	TSet<TWeakObjectPtr<UWeaponState>> M_KnownWeapons;
	FDelegateHandle M_SpawnedHandle;
	FDelegateHandle M_DestroyedHandle;

	void StartRecording(UWorld& World);
	void RecordFrame(const UWorld& World, float DeltaTime);
	void CountShots(const UWorld& World, double NowRealSeconds);
	void NoteMissions(const UWorld& World);
	void WriteWindowRow(UWorld& World);
	void PinCamera(UWorld& World);
	void WriteResult();
	void OnActorSpawned(AActor* Actor);
	void OnActorDestroyed(AActor* Actor);
	/** @return 0 for player 1, 1 for player 2, 2 for any other owner; -1 when the actor is not a unit. */
	static int32 GetOwnerSlot(const AActor* Actor);
#endif
};
