// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#include "SniperWeaponTestSubsystem.generated.h"

class ASquadController;
class ASquadUnit;
class ATankMaster;
class ACameraActor;

enum class ESniperWeaponTestStep : uint8
{
	StartGame,
	WaitSquads,
	ShootInfantry,
	ShootTank,
	Done
};

/**
 * @brief -SniperWeaponTest (optionally -SniperWeaponTestAt=X,Y): a Gebirgsjägerin sniper squad of player 1 faces a
 * held-fire Mosin squad of player 2, then a held-fire Pz IV H. Checks the rifles fire as UWeaponStateSniper, every
 * soldier they hit dies outright (none is left wounded), their aim laser shows and rests on infantry, and the tank
 * survives regular small arms fire. Logs RTS_SNIPER lines and quits with RTS_SNIPER RESULT PASS|FAIL.
 * Map tests only: compiles to nothing without RTS_WITH_MAP_TESTS.
 */
UCLASS()
class RTS_SURVIVAL_API USniperWeaponTestSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }
	virtual bool IsTickableInEditor() const override { return false; }

#if RTS_WITH_MAP_TESTS

private:
	struct FTrackedTarget
	{
		TWeakObjectPtr<ASquadUnit> Soldier;
		bool bWasWoundedAlive = false;
		bool bDied = false;
	};

	ESniperWeaponTestStep M_Step = ESniperWeaponTestStep::StartGame;
	FVector M_Arena = FVector::ZeroVector;
	TWeakObjectPtr<ASquadController> M_SniperSquad;
	TWeakObjectPtr<ASquadController> M_TargetSquad;
	TWeakObjectPtr<ATankMaster> M_Tank;
	TArray<FTrackedTarget> M_Targets;
	double M_StartRealSeconds = -1.0;
	float M_StepStartSeconds = 0.f;
	float M_TankStartHealth = 0.f;
	int32 M_SniperRifles = 0;
	bool bM_SawLaser = false;
	bool bM_SawLaserOnInfantry = false;
	bool bM_SawLaserOnTank = false;
	int32 M_Passed = 0;
	int32 M_Failed = 0;
	// Side view of the firing lane for the screenshots in Saved/SniperWeaponTest.
	TWeakObjectPtr<ACameraActor> M_Camera;
	bool bM_ShotInfantryLaser = false;
	bool bM_ShotTankLaser = false;

	bool TryStartGame() const;
	void UpdateCamera();
	void Screenshot(const FString& Label) const;
	void KeepGameRunning() const;
	void SpawnSquads();
	void TickWaitSquads();
	void BeginShootInfantry();
	void TickShootInfantry();
	void TrackTargetHealth();
	void BeginShootTank();
	void TickShootTank();
	void HoldTargetFire() const;
	// Returns whether any sniper laser is visible; OutOnInfantry tells whether one rests on a soldier.
	bool SampleSniperLasers(bool& bOutOnInfantry);
	void Finish(const FString& Reason);
	void Check(bool bCondition, const FString& Name, const FString& Detail);
	bool TryGetGroundZ(const FVector& Location, float& OutGroundZ) const;
	float GetGameSeconds() const;

#endif
};
