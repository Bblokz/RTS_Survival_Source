// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "PDUnitsMapTest.generated.h"

class APDBurster;
class APDLatcher;
class APDMortarBloom;
class ATankMaster;
class UHealthComponent;

/** What a creature did during its fight, collected every frame. */
struct FPDFightNotes
{
	float SwellSeconds = 0.f;
	float SecondsSinceBurst = 0.f;
	float RideSeconds = 0.f;
	// Seconds of that far out of every camera's view.
	float UnseenRideSeconds = 0.f;
	int32 LeapsUnseen = 0;
	bool bWasLeaping = false;
	// The optimizer treats its mesh again as it likes after it let go.
	bool bPoseIsGivenBack = false;
	// When its victim died, or it was killed on its victim; 0 before.
	double RideEndTime = 0.0;
	bool bKilledOnVictim = false;
	float VictimCmsAfterRide = 0.f;
	// Fastest it drove with the creature on it, and what it can do without.
	float VictimCms = 0.f;
	float VictimFreeCms = 0.f;
	bool bVictimDrives = false;
	bool bHangsOnVictim = false;
	bool bCanBeShotOff = false;
	int32 NumMarks = 0;
	bool bWasBraced = false;
	int32 NumGrowthPieces = 0;
	// Soldiers of a Husk Squad that wear their growth, and whose head has burst as they died.
	int32 NumHuskSoldiers = 0;
	int32 NumWearGrowth = 0;
	int32 NumHeadsBurst = 0;
	// Orders it off its victim once: 0 not yet, 1 ordered, 2 looked at.
	int32 LetGoStep = 0;
	double LetGoTime = 0.0;
	float FriendHealth = 0.f;
	// For a creature that has to touch: how long it truly stood in reach before its victim lost anything.
	bool bHasToTouch = false;
	float SecondsInReach = 0.f;
	float MostSecondsInReach = 0.f;
};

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
	static float GetFullHealth(AActor* Unit);

	/** A run without graphics has no fog: the enemy then stays hidden and the player's units are never seen. */
	static void ShowToEverybody(AActor* Unit);

	/** @brief Gets the match under way without a player at the controls. @return Whether it runs. */
	static bool StartMatch(UWorld& World);
	/** Lets the test run before the spawner Blueprint has the rows; the log says so. */
	static void AddMissingRows(UWorld& World);
	/** The units that stand on the map would join the fight. */
	static void ClearEnemies(UWorld& World);
	static FVector PutOnGround(const UObject& Context, const FVector& Location);
	static bool GetIsReady(AActor* Unit);
	static void Kill(AActor* Unit);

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

	// Soldiers of the unit's own side beside its victim.
	UPROPERTY()
	TWeakObjectPtr<AActor> M_Friend;

	UPROPERTY()
	TWeakObjectPtr<AActor> M_Camera;

	FPDFightNotes M_Notes;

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
	void StartCase();
	void NextCase();
	void TickSpawning();
	void CheckSpawnedUnit(AActor& Unit);
	void TickMoving();
	/** Without graphics nobody sees it, and the bones that the foot marks are read from would rest. */
	void KeepBonesMoving() const;
	/** A mark for every claw that landed on the way, and none for what has no claws on the ground. */
	void CheckFootMarks();
	void TickSpawningVictim();
	void TickAttacking();
	void FinishAttack(bool bHurt);
	/** Watches what is special about each creature during the fight. */
	void NoteFight();
	/** @brief By balls round the creature and not by the distance it reads itself, which may be what is wrong. */
	void NoteReach();
	void NoteLatcher(const APDLatcher& Latcher);
	/** @brief Player 1's Latcher works far from every camera, player 2's right before it. */
	void PlaceCamera();
	/** @return Whether the optimizer has the creature at its furthest level. */
	static bool GetIsFarOutOfView(const AActor& Creature);
	void NoteVictimUnderLatcher(ATankMaster& Prey);
	void OrderLatcherOff(APDLatcher& Latcher);
	/**
	 * @brief Player 1's Latcher rides until its victim dies, player 2's is killed on its victim.
	 * @return Whether the test still looks at what comes after that.
	 */
	bool GetWatchesEndOfRide();
	void CheckEndOfRide();
	void NoteHusks();
	void NoteBurster(APDBurster& Burster);
	void CheckNotes();
	void CheckLatcherNotes();
	void CheckBursterNotes();
	/**
	 * @brief A vehicle that cannot be damaged is exactly as visible as before unless it is under the ground, and surfacing
	 * gives it back the setting it had.
	 */
	void CheckFooting(ATankMaster& Vehicle);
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
	FVector PutOnGround(const FVector& Location) const { return PutOnGround(*this, Location); }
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
	/** @brief How close two of a pack are where the move ends. */
	void CheckSpacing();
	bool GetIsUnitStanding() const;
	/** @brief The wreck of the last case and the men who climb out of it would catch the shells of this one. */
	void ClearWrecksAndCrews() const;
	/** Each loss of health, with the shells that are near at that moment. */
	void LogLosses();
	void LogLoss(AActor* Unit, const TCHAR* Name, float& InOutLast) const;
	static FVector GetCentre(AActor* Unit);
};
