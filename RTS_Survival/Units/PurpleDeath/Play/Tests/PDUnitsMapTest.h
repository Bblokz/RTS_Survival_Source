// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "PDUnitsMapTest.generated.h"

class UHealthComponent;

UENUM()
enum class EPDUnitsTestPhase : uint8
{
	WaitingForStart,
	Spawning,
	Moving,
	SpawningVictim,
	Attacking,
	RammingWall,
	Dying,
	GrowingCover,
	StandingInCover,
	Finished
};

/**
 * @brief -PDUnitsTest: spawns each creature of the Purple Death through the async spawner for player 1 and for player 2,
 * lets it drive, fight an ordinary unit that shoots back, and die. At the end creatures and ordinary units stand in the
 * growth's cover. -PDUnitsAnchorX= -PDUnitsAnchorY= choose the place, -PDUnitsOnly=Ram one creature, -PDUnitsNoCover
 * leaves the end out, -PDUnitsStay does not quit. Logs PD_UNITS_TEST; not in shipping.
 */
UCLASS()
class UPDUnitsMapTest : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }

	/** Soldiers of a squad, or the vehicle itself. */
	static TArray<AActor*> GetBodies(AActor* Unit);
	static float GetHealth(AActor* Unit);

	/** A run without graphics has no fog: the enemy then stays hidden and the player's units are never seen. */
	static void ShowToEverybody(AActor* Unit);

private:
	EPDUnitsTestPhase M_Phase = EPDUnitsTestPhase::WaitingForStart;
	double M_PhaseStart = 0.0;
	double M_StartTime = -1.0;
	int32 M_Case = 0;
	int32 M_NumPassed = 0;
	int32 M_NumFailed = 0;
	FVector M_Anchor = FVector::ZeroVector;
	FVector M_MoveGoal = FVector::ZeroVector;
	FVector M_MoveStart = FVector::ZeroVector;

	UPROPERTY()
	TWeakObjectPtr<AActor> M_Unit;

	UPROPERTY()
	TWeakObjectPtr<AActor> M_Victim;

	UPROPERTY()
	TWeakObjectPtr<AActor> M_Wall;

	// Creatures first, ordinary units after them.
	UPROPERTY()
	TArray<TWeakObjectPtr<AActor>> M_InCover;

	// The single creatures or vehicles whose end is watched.
	TArray<TWeakObjectPtr<AActor>> M_Dying;
	TArray<float> M_CoverHealth;
	float M_UnitHealth = 0.f;
	float M_VictimHealth = 0.f;
	float M_LowestUnitHealth = 0.f;
	bool bM_HasLainDead = false;
	// How long the walker drove with planted legs. It looks ten times a second whether it moves.
	float M_BracedDrivingSeconds = 0.f;
	bool bM_OrderedAttack = false;
	double M_NextFightLog = 0.0;
	float M_LastUnitHealth = 0.f;
	float M_LastVictimHealth = 0.f;

	double GetNow() const;
	double GetPhaseSeconds() const { return GetNow() - M_PhaseStart; }
	void EnterPhase(EPDUnitsTestPhase Phase);
	void Check(bool bPassed, const FString& What, const FString& Details = FString());
	void Finish();

	void TickWaitingForStart();
	/** Lets the test run before the spawner Blueprint has the rows; the log says so. */
	void AddMissingRows();
	/** The units that stand on the map would join the fight. */
	void ClearEnemies() const;
	void StartCase();
	void NextCase();
	void TickSpawning();
	void CheckSpawnedUnit(AActor& Unit);
	void TickMoving();
	void TickSpawningVictim();
	void TickAttacking();
	void FinishAttack(bool bHurt);
	void StartWall();
	void TickRammingWall();
	void StartDying();
	void TickDying();
	void StartCover();
	void TickGrowingCover();
	void TickStandingInCover();

	/**
	 * @brief Spawns a unit through the game's own spawner.
	 * @param Type Kind of unit.
	 * @param Subtype Its subtype, as a number.
	 * @param Owner Player it belongs to.
	 * @param Location Where; put on the ground.
	 * @param Slot Which member gets it: see the cpp.
	 */
	void Spawn(uint8 Type, uint8 Subtype, int32 Owner, const FVector& Location, int32 Slot);
	void OnSpawned(AActor* Actor, int32 Slot);
	FVector PutOnGround(const FVector& Location) const;
	/** Once a second while something fights or rams: where each body is and what it is doing. */
	void LogFight();
	/** What each weapon of the vehicle aims at and whether it is loaded. */
	static FString DescribeWeapons(const AActor& Vehicle);
	/** Which parts of the victim a weapon of the unit can hit. */
	void LogVictimParts() const;
	/** @brief Level lines at the victim at several heights: which of them hit it, and which part. */
	void LogLinesAtVictim() const;
	double M_NextLineLog = 0.0;
	/** What a shell did to a plate, so that a shell that bounces shows in the log too. */
	void LogArmorHit(const struct FMapTestArmorHitReport& Hit);
	int32 M_NumBounced = 0;
	void LogShot(const struct FMapTestShellLaunchReport& Shot);
	/** @brief Where the last quill is, every frame until it stops. */
	void FollowQuill();

	/** Gun whose quill still has to be found among the projectiles. */
	TWeakObjectPtr<AActor> M_GunOfQuill;
	TWeakObjectPtr<AActor> M_Quill;
	FVector M_QuillWas = FVector::ZeroVector;
	/** @brief How close two of a pack are where the move ends. */
	void CheckSpacing();
	/** Each loss of health, with the shells that are near at that moment. */
	void LogLosses();
	void LogLoss(AActor* Unit, const TCHAR* Name, float& InOutLast) const;
	static FVector GetCentre(AActor* Unit);
	static bool GetIsReady(AActor* Unit);
	static void Kill(AActor* Unit);
};
