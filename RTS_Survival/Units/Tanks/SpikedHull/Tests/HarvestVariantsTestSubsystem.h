// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "HarvestVariantsTestSubsystem.generated.h"

class ACPPController;
class ASceneCapture2D;
class ASquadController;
class ATankMaster;
class UTextureRenderTarget2D;
class UWeaponState;

enum class EHarvestVariantsTestStep : uint8
{
	Inactive,
	WaitingForGameStart,
	Spikes,
	Ram,
	DriveThrough,
	SowerShot,
	SowerBurn,
	Death,
	// -RTSHarvestBatch2Test: the seven T-34/85, T-34/100 and SU-100 versions.
	Lineup,
	Guns,
	Wrecks,
	// -RTSHarvestWallTest: the Yozh ram against a heavy-only wall.
	WallRam,
	Done
};

/**
 * @brief Plays the Soviet Harvest versions through their special rules in a game run started with
 * -RTSHarvestVariantsTest on a flat test map, and saves pictures to -RTSHarvestVariantsDir=.
 * Results are logged as RTS_HARVEST lines; the last one is RESULT PASS|FAIL. Not created in shipping.
 */
UCLASS()
class UHarvestVariantsTestSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }

private:
	EHarvestVariantsTestStep M_Step = EHarvestVariantsTestStep::Inactive;
	double M_StepStartRealSeconds = 0.0;
	float M_StepStartGameSeconds = 0.f;
	// Progress inside the current step (orders given, pictures taken).
	int32 M_Phase = 0;
	int32 M_Failures = 0;
	FVector M_Base = FVector::ZeroVector;
	FString M_Directory;

	UPROPERTY()
	TWeakObjectPtr<ACPPController> M_PlayerController;
	UPROPERTY()
	TWeakObjectPtr<ATankMaster> M_Dikobraz;
	UPROPERTY()
	TWeakObjectPtr<ATankMaster> M_Seyatel;
	UPROPERTY()
	TWeakObjectPtr<ATankMaster> M_RamTarget;
	UPROPERTY()
	TWeakObjectPtr<ASquadController> M_Squad;
	UPROPERTY()
	TObjectPtr<ASceneCapture2D> M_Capture;
	UPROPERTY()
	TObjectPtr<UTextureRenderTarget2D> M_RenderTarget;

	float M_RamTargetHealth = 0.f;
	float M_ClosestGap = 0.f;
	float M_AimedAtSeconds = 0.f;
	float M_NextShotLogSeconds = 0.f;
	FVector M_BurnTarget = FVector::ZeroVector;
	FVector M_SpikeSpot = FVector::ZeroVector;

	void EnterStep(EHarvestVariantsTestStep Step);
	float GetStepGameSeconds() const;
	void Expect(bool bCondition, const FString& What);
	void Finish();

	void TickWaitingForGameStart();
	bool TryStartGame();
	void KeepGameRunning() const;
	void FindBase();
	FVector OnGround(const FVector& Location) const;
	ATankMaster* SpawnTank(const TCHAR* ClassPath, const FVector& Location, float Yaw, uint8 Player) const;
	void DisableGuns(const ATankMaster* Tank) const;
	void RevealAll() const;
	void KillActor(AActor* Actor) const;

	void TickSpikes();
	void HoldSoldiersAgainstHull();
	void TickRam();
	void TickDriveThrough();
	int32 GetRamCount() const;
	float GetRamTargetHealth() const;
	float GetRamGap() const;
	void PutRamTargetInFront();
	void TickSowerShot();
	void TickSowerBurn();
	void TickDeath();
	int32 GetActiveGroundFireCount() const;

	// Batch 2 (HarvestBatch2Tests.cpp): spawn all seven with their stock tanks, try each gun, destroy them.
	UPROPERTY()
	TArray<TWeakObjectPtr<ATankMaster>> M_Versions;
	UPROPERTY()
	TWeakObjectPtr<ATankMaster> M_GunTarget;
	UPROPERTY()
	TWeakObjectPtr<AActor> M_Hedgehog;
	int32 M_Kit = 0;
	int32 M_Shots = 0;
	// Shots are counted from the gun itself: polling misses one that reloads and fires within a frame.
	TWeakObjectPtr<UWeaponState> M_CountedGun;
	int32 M_PendingShots = 0;
	float M_LastShotSeconds = 0.f;
	float M_LongestGapSeconds = 0.f;
	FRotator M_PartRotation = FRotator::ZeroRotator;
	void TickLineup();
	void CheckVersion(int32 Kit);
	void TickGuns();
	void StartGunKit();
	void FinishGunKit();
	void TickWrecks();

	// Wall ram (HarvestWallRamTests.cpp): one wall and one tank per lane, tanks in M_Versions.
	TArray<TWeakObjectPtr<AActor>> M_RamWalls;
	void TickWallRam();
	void SpawnWallRamLanes();
	void OrderThroughWalls();
	void CheckWallRam();

	void AimCamera(const FVector& LookAt, const FVector& Offset);
	void SavePicture(const FString& Name) const;
};
