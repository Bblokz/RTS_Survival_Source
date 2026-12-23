// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "RTS_Survival/Player/SquadMovePreview/SquadMovePreviewStances.h"

#include "TrenchPositionCrewTestSubsystem.generated.h"

class ACPPTurretsMaster;
class ACameraActor;
class ARTSFieldTrench;
class ARTSTrenchModification;
class ASquadController;
class ASquadUnit;
class URTSCoverFinderWorldSubsystem;

enum class EBuildingExpansionType : uint8;

UENUM()
enum class ETrenchPositionCrewTestStep : uint8
{
	WaitingForCoverScan,
	Digging,
	// The trench publishes its cover again with the position's spot marked.
	SettlingCover,
	WaitingForOperator,
	WaitingForEngagement,
	WaitingAfterOperatorDeath,
	WaitingForObserver,
	CheckingSuppressedObserver,
	ResumingObserver,
	WaitingForGroundCrew,
	AttackingGroundInRange,
	AttackingGroundOutOfReach,
	WaitingForAttackTarget,
	WaitingForSquadToLeave,
	CheckingSilence,
	Done
};

/**
 * @brief Map test of who works a trench position, started with -TrenchPositionCrewValidate on
 * TestCover/TestFieldTrench (player squads on a navmesh, with -NullRHI). A trench is dug beside a player squad and an
 * MG 42 is set onto it. The test checks: the move preview puts a soldier on the spot behind the gun when the cursor is
 * at the position; the squad ordered there mans the gun; an enemy squad spawned straight behind the way the gun was
 * set is engaged, the gun turns to it and fires, and the soldier walks round the post to stay behind the gun; the gun
 * loses its soldier when he dies and another soldier of the trench takes it over; and once the squad has left, the
 * gun neither aims nor fires at a fresh enemy. The soldiers of both sides are made too tough to die of the fight, so
 * each of these can be seen; the test kills whom it needs gone.
 * With -TrenchPositionCapture=<directory> (and -RenderOffscreen instead of -NullRHI) it also sets the other positions
 * onto a second trench and writes screenshots of the positions and of the manned gun.
 * Logs RTS_TRENCH_POSITION_CREW_TEST; the last line holds RESULT PASS or FAIL. Not in shipping.
 */
UCLASS()
class UTrenchPositionCrewTestSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }

private:
	ETrenchPositionCrewTestStep M_Step = ETrenchPositionCrewTestStep::WaitingForCoverScan;
	float M_StepStartSeconds = -1.0f;
	float M_TestStartSeconds = -1.0f;
	int32 M_FailedCheckCount = 0;
	bool bM_IsFinished = false;
	int32 M_ExitFramesLeft = 0;

	TWeakObjectPtr<ARTSFieldTrench> M_Trench;
	// Only when screenshots were asked for.
	TWeakObjectPtr<ARTSFieldTrench> M_ShowcaseTrench;
	TWeakObjectPtr<ACameraActor> M_CloseUpCamera;
	FVector M_ShowcaseStart = FVector::ZeroVector;
	TWeakObjectPtr<ARTSTrenchModification> M_Position;
	TWeakObjectPtr<ASquadController> M_Squad;
	TWeakObjectPtr<ASquadController> M_Enemy;
	TWeakObjectPtr<ASquadController> M_FreshEnemy;
	// The soldier the squad is sent after, far away, and when his state was last logged.
	TWeakObjectPtr<ASquadUnit> M_DistantTarget;
	float M_LastLeaveLogSeconds = -1.0f;
	FString M_LastLeaveLogState;
	// A target search that answers after an attack order must not replace the ordered target.
	void CheckGunKeepsGroundOrder(ACPPTurretsMaster* Gun, const FVector& Ground, ASquadController* Enemy);
	void CheckSoldiersKeepAttackOrder(ASquadController* Squad, ASquadUnit* OrderedTarget, ASquadController* Enemy);
	TWeakObjectPtr<ASquadUnit> M_KilledOperator;
	FVector M_TrenchStart = FVector::ZeroVector;
	// Where the squad stood before it was ordered to the gun; it is sent back there.
	FVector M_SquadHome = FVector::ZeroVector;
	FVector M_EnemyLocation = FVector::ZeroVector;
	float M_SuppressionStartedAt = -1.0f;
	int32 M_ShotsBeforeSuppression = 0;
	int32 M_ShotsWhenEnemySpawned = 0;
	float M_NextEngagementLogSeconds = 0.0f;
	// How long the gun stood unmanned with a living enemy in front of it.
	float M_UnmannedSecondsWithEnemy = 0.0f;
	// Ticks in which the unmanned gun held a target.
	int32 M_UnmannedTargetTicks = 0;
	int32 M_UnmannedShotsWhenSquadLeft = 0;

	void Check(const bool bCondition, const FString& Description, const FString& Details = FString());
	void EnterStep(const ETrenchPositionCrewTestStep NewStep);
	float GetStepSeconds() const;
	void Finish();

	void TickWaitingForCoverScan(const URTSCoverFinderWorldSubsystem& CoverFinder);
	void TickDigging();
	void TickSettlingCover(const URTSCoverFinderWorldSubsystem& CoverFinder);
	void TickWaitingForOperator();
	void TickWaitingForEngagement();
	void TickWaitingAfterOperatorDeath();
	void TickObservationPost();
	void TickWaitingForAttackTarget();
	/** @brief Orders the squad to attack ground behind the manned Panzerschreck, inside its range. */
	void TickWaitingForGroundCrew();
	/** @brief The gun takes the ground order, turns and fires, and its soldier stays on it with the squad. */
	void TickAttackingGroundInRange();
	/** @brief Ground beyond the gun: its soldier lets it go and takes the order with his own weapon. */
	void TickAttackingGroundOutOfReach();
	/** @brief Refits the MG 42, calls the squad back to it and spawns the far enemy of the attack order step. */
	void StartDistantAttackStep();
	/** @return Ground in the gun's range and arc well round from the way it was set; false when none was found. */
	bool FindGroundBehindGun(FVector& OutGround) const;
	/** @brief Logs where the gun, the barrel as drawn and the soldier point, against the yaw to the ordered ground. */
	void ReadGroundEngagement();
	bool RefitOccupiedPiece(EBuildingExpansionType Type);
	void TickWaitingForSquadToLeave();
	void LogSquadLeaving();
	void TickCheckingSilence(const float DeltaTime);

	/** @return False when no player squad stands beside ground a trench fits on. */
	bool SpawnTrenchBesideSquad();
	/** @brief The move preview plans a soldier onto the spot behind the gun for a cursor at or near the position. */
	void CheckPreviewPicksOperatorSpot(const URTSCoverFinderWorldSubsystem& CoverFinder, const FVector& Cursor,
	                                   const FString& Label);
	/** @return The enemy squad, spawned behind the way the gun was set; null when it did not spawn. */
	ASquadController* SpawnEnemyBehindGun();
	bool OrderSquadTo(const FVector& Location) const;
	/** @brief Gives the squad's soldiers health no fight of this test takes, so they live until the test is through. */
	static void MakeSquadTough(ASquadController* Squad);
	static void KillSquad(ASquadController* Squad);
	/** @brief Kills the player's soldiers around the gun, so none of them answers its call for a crew. */
	void KillPlayerSoldiersNearGun(ASquadController* SparedSquad) const;

	/** What the gun and its soldier do about the enemy; read every tick and kept as the best seen so far. */
	struct FEngagement
	{
		bool bHasTarget = false;
		// The target lies behind the way the gun was set.
		bool bTargetIsBehind = false;
		bool bGunAimsAtTarget = false;
		bool bHasFired = false;
		bool bSoldierIsBehindGun = false;
		float GunOffTargetDegrees = 180.0f;
		float TargetOffStartFacingDegrees = 0.0f;
		// How far he stands from the place the position's definition gives him at the gun as it is turned.
		float SoldierOffPlaceCm = 100000.0f;

		bool GetIsComplete() const
		{
			return bHasTarget && bTargetIsBehind && bGunAimsAtTarget && bHasFired && bSoldierIsBehindGun;
		}

		/** @brief Keeps what either reading showed: the fight is over in seconds, so each fact is taken when seen. */
		void Merge(const FEngagement& Other);
	};

	// The best the gun and its soldier showed against the enemy behind them.
	FEngagement M_BestEngagement;

	/** What the gun and its soldier made of the attack ground order; the best seen while the order lasts. */
	struct FGroundEngagement
	{
		FVector Ground = FVector::ZeroVector;
		TWeakObjectPtr<ASquadUnit> Operator;
		int32 ShotsWhenOrdered = 0;
		float GunOffGroundDegrees = 180.0f;
		// Only meaningful while the gun is drawn (a capture run); bones do not move without rendering.
		float DrawnBarrelOffGunDegrees = 180.0f;
		// How far he stands from the place the position's definition gives him at the gun as it is turned.
		float SoldierOffPlaceCm = 100000.0f;
		// Worst seen while the gun is on the ground: how far the soldier looks away from the barrel. An enemy beside
		// the trench is what his own hidden rifle would pick and turn him to.
		float SoldierFacingOffGunDegrees = 0.0f;
		TWeakObjectPtr<ASquadController> SideEnemy;
		bool bOwnWeaponPickedSideEnemy = false;
		bool bOperatorKeptGun = true;
		bool bSquadStayed = true;
		bool bAskedForCapture = false;
		float NextLogSeconds = 0.0f;
	};

	FGroundEngagement M_GroundEngagement;

	/** A screenshot still to take: the camera looks at Focus, settles, and the picture is written. */
	struct FPendingCapture
	{
		FString MomentName;
		FVector Focus = FVector::ZeroVector;
		// Where a close-up camera stands from Focus; zero for the player's own camera above it.
		FVector CloseUpOffset = FVector::ZeroVector;
	};

	enum class ECaptureState : uint8
	{
		Idle,
		// The camera looks at the first pending capture and waits for the view to settle.
		Settling,
		// The picture was asked for; it is written at the end of that frame, so the capture stays pending one more.
		Requested
	};

	// Empty unless screenshots were asked for.
	FString M_CaptureDirectory;
	// Taken one after the other; a step that shows something waits until this is empty.
	TArray<FPendingCapture> M_PendingCaptures;
	ECaptureState M_CaptureState = ECaptureState::Idle;
	float M_CaptureDueSeconds = 0.0f;
	UPROPERTY()
	FSquadMovePreviewStances M_PreviewMarkers;
	bool bM_CapturedOperatorPreview = false;
	bool bM_CapturedObserver = false;
	bool bM_AskedForEngagementCapture = false;
	bool bM_FilledShowcaseTrench = false;

	bool GetIsCapturing() const { return not M_CaptureDirectory.IsEmpty(); }
	void ScheduleCapture(const FString& MomentName, const FVector& Focus, const FVector& CloseUpOffset);
	/** @brief Both sides of the trench, close: the post, the gun and the soldier at it. */
	void ScheduleCloseUps(const FString& MomentName, const FVector& Focus);
	void TickCaptures();
	void AimCameraAt(const FPendingCapture& Capture);
	/** @brief A second trench with the positions the crew checks do not use, far enough not to call the squad. */
	void SetShowcasePositions();
	void FillShowcaseTrench();

	FEngagement ReadEngagement() const;
	void CheckEngagement(const FEngagement& Engagement);
};
