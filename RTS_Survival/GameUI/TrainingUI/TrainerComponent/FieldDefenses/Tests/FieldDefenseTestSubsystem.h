// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingOptions/TrainingOptions.h"

#include "RTS_Survival/Buildings/FieldTrench/Anchors/FieldTrenchAnchorComponent.h"
#include "FieldDefenseTestSubsystem.generated.h"

class ABuildingExpansion;
class ARTSFieldTrench;
class UFieldTrenchAnchorComponent;
class UFieldTrenchPlacementComponent;
struct FFieldTrenchPiecePlacement;
class ACPPController;
class ANomadicVehicle;

/** Per-frame placement panel samples of UFieldDefenseTestSubsystem, reported with the next panel check. */
struct FFieldDefenseTestPanelSamples
{
	int32 FramesSampled = 0;
	int32 FramesCovering = 0;
	FString FirstCoveringDetails;
};

/**
 * Per-frame reads of the active item's menu clock in the hold phase. The clock must only ever run down: the menu
 * refreshes every second, and a refresh that restarts it from whole seconds shows as a step back.
 */
struct FFieldDefenseTestClockSamples
{
	int32 FramesSampled = 0;
	int32 StepsBack = 0;
	float LargestStepBackSeconds = 0.f;
	FString LargestStepBackDetails;
	// The item the last read belongs to; a new item restarts the clock, so reads only compare within one item.
	FTrainingOption Option;
	int32 QueuedCountOfOption = 0;
	float LastSecondsLeft = -1.f;
};
class AStaticPreviewMesh;
class URTSRequirement;
class UTrainerComponent;

/** The crane's own field defense queue in the -FieldDefenseValidateSupplyCrane phase, see FieldDefenseSupplyCraneTest.cpp. */
struct FSupplyCraneQueueTestState
{
	// The queue the crane got when it finished; held weakly, the crane is killed at the end.
	TWeakObjectPtr<UTrainerComponent> CraneTrainer;
	TWeakObjectPtr<ABuildingExpansion> Crane;
	FVector PitSpot = FVector::ZeroVector;
	FVector DeathPitSpot = FVector::ZeroVector;
	float PitStartSeconds = 0.f;
	// Set once the crane's pit and the HQ's harvester gained progress in the same tick: the queues train side by side.
	bool bSawCraneAndHqTrainTogether = false;
	int32 HqQueuedHarvestersAtCraneDeath = 0;
	// The working crane (UBxpCraneRigComponent): how far it slewed / lowered while its pit counted down.
	float RigMaxYawDeg = 0.f;
	float RigMaxDropCm = 0.f;
	float RigRestWaitStartSeconds = 0.f;
};
/** The trenches of the -FieldDefenseValidateTrenchEndJoin phase, see FieldDefenseTrenchEndJoinTest.cpp. */
struct FTrenchEndJoinTestState
{
	// Laid first, capped at both ends; the other two continue it.
	TWeakObjectPtr<ARTSFieldTrench> BaseTrench;
	// Started on the base trench's far end.
	TWeakObjectPtr<ARTSFieldTrench> FromEndTrench;
	// Drawn onto the base trench's start end, which snaps its end.
	TWeakObjectPtr<ARTSFieldTrench> OntoEndTrench;
	int32 BasePieceCountBeforeJoin = 0;
	int32 OntoEndPieceCountBeforeLoss = 0;
	// When the hover that shows the base trench's free ends started; negative before it.
	float HoverStartSeconds = -1.f;
};
/** The trenches of the -FieldDefenseValidateTrenchSideJoin phase, see FieldDefenseTrenchSideJoinTest.cpp. */
struct FTrenchSideJoinTestState
{
	// A long straight trench; the others join its side.
	TWeakObjectPtr<ARTSFieldTrench> BaseTrench;
	// Drawn onto the side at a slant.
	TWeakObjectPtr<ARTSFieldTrench> OntoSideTrench;
	// Started opposite the first junction, which becomes a crossing.
	TWeakObjectPtr<ARTSFieldTrench> CrossingTrench;
	// Joins a trench of which nothing is dug yet.
	TWeakObjectPtr<ARTSFieldTrench> PlannedBaseTrench;
	TWeakObjectPtr<ARTSFieldTrench> OntoPlannedTrench;
	FVector2D BaseStart = FVector2D::ZeroVector;
	FVector2D Along = FVector2D::ZeroVector;
	FVector2D Side = FVector2D::ZeroVector;
	FVector2D JunctionCentre = FVector2D::ZeroVector;
	FVector2D BranchPort = FVector2D::ZeroVector;
	float BaseLengthBefore = 0.0f;
	// When the picture that is waited for was asked for; negative when none is.
	float CaptureStartSeconds = -1.f;
};

/** The trenches of the -FieldDefenseValidateTrenchLink phase, see FieldDefenseTrenchLinkTest.cpp. */
struct FTrenchLinkTestState
{
	// In the order they were laid; null for one that is not built.
	TArray<TWeakObjectPtr<ARTSFieldTrench>> Trenches;
	// Confirmed, and not yet among the trenches.
	TWeakObjectPtr<ARTSFieldTrench> LastTrench;
	// Stands in for the trench port of a pit.
	TWeakObjectPtr<UFieldTrenchAnchorComponent> PortAnchor;
	FVector2D Origin = FVector2D::ZeroVector;
	FVector2D Along = FVector2D::ZeroVector;
	FVector2D Side = FVector2D::ZeroVector;
};
struct FTrainingQueueItem;
enum class ERTSResourceType : uint8;

UENUM()
enum class EFieldDefenseTestPhase : uint8
{
	Inactive,
	WaitingForStart,
	ExpandingHQ,
	// A unit trains first; the first pit is planned behind it and its preview must wait.
	PlanningFirstPit,
	WaitingBehindUnit,
	// The first pit is built; its bar follows the queue item, also through a pause.
	Constructing,
	WaitingForFinish,
	// A planned pit is cancelled (nothing to refund) and so is one under construction (its paid part is refunded).
	CancellingPlanned,
	// A pit under construction is put on hold from its training item: the harvester behind it trains, the pit's bar
	// stands still and the item shows the hold. A shortage shows on the harvester's item; with both held nothing
	// trains, and released they continue. With -FieldDefenseCapture the item is rendered in every look.
	HoldingOptions,
	CancellingConstructing,
	// A pit destroyed while it is built leaves the queue and the next pit starts.
	LosingConstruction,
	// The leFH and sFH pits unlock with a Communication Center; a planned leFH pit goes when it is lost.
	CheckingTierTwo,
	// The player's own way: a click on the training item, the cursor over the map, a click there, and a right click
	// on the item (pause, then cancel). Sent as viewport mouse events; the real cursor of the machine stays put.
	PlacingWithMouse,
	// Eight pits planned behind another unit; the ninth is refused.
	PlanningAhead,
	WaitingForNextConstruction,
	CheckingOwnerDeath,
	// -FieldDefenseValidateTrench: the field trench of the Barriers tab is laid out with two clicks along a bent
	// path, dug and paid piece by piece; it waits while the player cannot pay, and a trench that was not
	// confirmed goes when the placement is cancelled.
	LayingTrench,
	// -FieldDefenseValidateTrenchAnchor: a Flak 37 pit is built; a trench started near its anchor joins it and opens
	// its neck once the first piece is dug; a trench drawn towards the free anchor joins it at its end; and when
	// the pit goes, the trench caps the end that was joined to it.
	LayingAnchoredTrench,
	// -FieldDefenseValidateEnemyTrenches: six Soviet pits of the enemy AI (player 2) stand as in a level, away from
	// the HQ. The AI's base trench component, started with its strategic AI, digs a Soviet trench out of every
	// pit's anchor (the necks show) and fire trench sections on an arc facing the HQ, its plans hidden; the
	// player's HQ trench stays German beside it.
	DiggingEnemyBaseTrenches,
	// -FieldDefenseValidateTrenchMouse (with -RenderOffscreen): the trench is laid out the player's way, with viewport
	// mouse events and the real cursor trace instead of the test cursor: picked in the Barriers tab, started on the
	// Flak 37 pit's anchor, drawn and confirmed while the button is held past the marquee time (no marquee may start),
	// dug, and its pieces must have every LOD drawable. A barbed wire hold and a control hold without any line
	// placement (which must start the marquee) follow. Captures at the default and the farthest zoom.
	LayingTrenchWithMouse,
	// -FieldDefenseValidateSupplyCrane: the Strike Division supply crane in the HQ's Economy tab, locked until a Gamma
	// Facility stands, then planned, built like a field defense and checked for its shell-hole damage; a second crane
	// planned while the Gamma Facility dies must leave the queue and lock again. The built crane's own queue (the HQ's
	// Field Defenses and Barriers tabs) is picked through the selection and menu, builds a pit while the HQ trains,
	// and its planned pit dies with the crane. See FieldDefenseSupplyCraneTest.cpp.
	BuildingSupplyCrane,
	// -FieldDefenseValidateTrenchEndJoin: a trench is laid and dug; its end caps are trench anchors. A trench started
	// on its far end and one drawn onto its start end continue it: the caps there go and neither new trench has a cap
	// at the join. Removing a joining trench puts the cap back; removing the base trench caps the trench joined to it.
	// See FieldDefenseTrenchEndJoinTest.cpp.
	LayingJoinedTrenches,
	// -FieldDefenseValidateTrenchSideJoin: trenches join the side of a dug trench at a slant, opposite an existing
	// junction and on a trench that is only planned; a Tee or a Cross must close every gap. See
	// FieldDefenseTrenchSideJoinTest.cpp.
	LayingSideJoinedTrenches,
	// -FieldDefenseValidateTrenchJunction: branches that leave slanted, on a bend and in a short stretch, and the earth
	// banks beside them. See FieldDefenseTrenchJunctionTest.cpp.
	LayingTrenchJunctions,
	// -FieldDefenseValidateTrenchCrossing: one drag straight through one and two trenches, at a slant, from the side of
	// a trench, taken back, and through a trench without room for a Cross. See FieldDefenseTrenchCrossingTest.cpp.
	LayingCrossingTrenches,
	// -FieldDefenseValidateTrenchLink: trenches joined at both ends, to sides, ends, an undug trench, one trench twice
	// and a port, one with no room for it, and letting go of either end. See FieldDefenseTrenchLinkTest.cpp.
	LayingLinkedTrenches,
	// -FieldDefenseValidateMGTower: the MG tower (BTX_GerTwinMG42Pit) is planned and built from the queue. Its VAT
	// deploy plays along the queue, holds while the queue is paused, a second tower cancelled mid-build leaves no
	// deploy behind, and the built tower has its 3x range behaviour on three bullet-stream MG 42s. See
	// FieldDefenseMGTowerTest.cpp.
	BuildingMGTower
};

/** The towers of the -FieldDefenseValidateMGTower phase, see FieldDefenseMGTowerTest.cpp. */
struct FMGTowerTestState
{
	FVector TowerSpot = FVector::ZeroVector;
	FVector CancelSpot = FVector::ZeroVector;
	TWeakObjectPtr<ABuildingExpansion> Tower;
	float PauseStartSeconds = 0.f;
	float ProgressAtPause = -1.f;
	float StepStartSeconds = 0.f;
	float LastDeployProgress = -1.f;
	bool bSawDeployRise = false;
	bool bCapturedMidDeploy = false;
	// The fire-over-the-HQ step: an enemy squad stands behind the HQ, seen from a side camera.
	TWeakObjectPtr<class ASquadController> Enemy;
	TWeakObjectPtr<class ACameraActor> SideCamera;
	TWeakObjectPtr<AActor> LastTarget;
	FVector EnemySpot = FVector::ZeroVector;
	TArray<int32> MagAtEnemySpawn;
	int32 EnemySoldiersAtSpawn = 0;
	float EnemyHealthAtSpawn = 0.f;
	float FirstTargetSeconds = -1.f;
	bool bTargetedEnemy = false;
	bool bCapturedFiring = false;
};

/**
 * @brief Map test of the HQ's field defenses, started with -FieldDefenseValidate on UT_Nomadics, which holds a German HQ
 * truck on a navmesh. It expands the HQ and drives the player controller the way the training menu does. It checks that a planned
 * pit waits behind a unit in training, blocks its footprint, refuses a slope, is built at its spot with a progress bar
 * that follows its queue item through a pause; cancels (with refunds), a pit lost while building, the Communication
 * Center requirement both ways, that only eight pits can be planned ahead, and that the HQ's death destroys the
 * previews and the unfinished pit but not the finished one. Logs RTS_FIELD_DEFENSE_TEST; not in shipping.
 */
UCLASS()
class UFieldDefenseTestSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }

private:
	EFieldDefenseTestPhase M_Phase = EFieldDefenseTestPhase::WaitingForStart;
	float M_PhaseStartSeconds = -1.f;
	float M_PhaseTimeoutSeconds = 0.f;
	// Steps of the current phase; one step per tick so that new previews are in the physics scene for the next one.
	int32 M_PhaseStep = 0;
	// Mouse phase: the first viewport click only fixes a field defense's spot; this marks the confirming click as sent.
	bool bM_SentPlacementConfirmClick = false;
	int32 M_FailedCheckCount = 0;
	float M_NextStatusSeconds = 0.f;

	UPROPERTY()
	TWeakObjectPtr<ANomadicVehicle> M_HQ;

	UPROPERTY()
	TWeakObjectPtr<UTrainerComponent> M_Trainer;

	// The first pit: planned behind a unit, then built; it must outlive the HQ.
	FVector M_FirstPitSpot = FVector::ZeroVector;

	UPROPERTY()
	TWeakObjectPtr<ABuildingExpansion> M_FirstPit;

	// The tiles the first pit's planned preview reserved (world XY centres) and the grid step; the built pit must
	// take up exactly these.
	TArray<FVector2D> M_FirstPitPlannedTiles;
	float M_FirstPitTileStep = 0.f;
	float M_FirstPitTileHeight = 0.f;

	float M_ConstructionStartSeconds = 0.f;
	float M_PausedTrainedSeconds = 0.f;
	float M_PausedBarElapsedSeconds = 0.f;
	bool bM_SawPitBeforeItsTurn = false;

	// The pits planned ahead: their spots and previews; the HQ's death must destroy the previews.
	TArray<FVector> M_PlannedSpots;

	UPROPERTY()
	TArray<TWeakObjectPtr<AStaticPreviewMesh>> M_PlannedPreviews;

	UPROPERTY()
	TWeakObjectPtr<ABuildingExpansion> M_PitUnderConstructionAtDeath;

	// Spots and the pit the cancel, loss and requirement phases work with.
	FVector M_PhaseSpot = FVector::ZeroVector;
	FVector M_SecondPhaseSpot = FVector::ZeroVector;
	float M_PhaseMarkSeconds = 0.f;

	UPROPERTY()
	TWeakObjectPtr<ABuildingExpansion> M_PhasePit;

	// The Communication Center spawned for the requirement checks.
	UPROPERTY()
	TWeakObjectPtr<AActor> M_TierTwoBuilding;

	// Where the mouse phase put the viewport cursor, in Slate's absolute coordinates.
	FVector2D M_CursorAbsolutePosition = FVector2D::ZeroVector;

	// Hold phase: the progress read when something was put on hold, which must then stand still.
	float M_HoldMarkPitBarElapsed = 0.f;
	float M_HoldMarkActiveProgress = 0.f;
	// Resources taken away to stall the harvester; given back after the shortage was seen.
	TMap<ERTSResourceType, int32> M_HoldDrainedResources;
	// The active item's clock read every frame while the released pit and then the harvester train.
	FFieldDefenseTestClockSamples M_ClockSamples;
	void SampleActiveItemClock();
	void CheckActiveItemClockRanSmoothly();

	// -FieldDefenseCapture: an item of the training menu's class, made off screen to render the hold looks.
	UPROPERTY()
	TObjectPtr<class UW_TrainingItem> M_LookSnapshotItem;

	// The size the live item has in the menu; the off screen item is rendered at it.
	FVector2D M_LookSnapshotSize = FVector2D::ZeroVector;

	// The live item's DPI scale on screen (about 0.67 at 720p); the "real" renders use it to show true pixel size.
	float M_LookSnapshotScreenScale = 1.f;

	/** @brief Makes the off screen item with the option's icon; it is rendered a moment later, once the icon loaded. */
	void PrepareTrainingItemLookSnapshots(const FTrainingOption& Option);
	int32 M_QueuedBeforeMouse = 0;

	void Check(const bool bCondition, const FString& Description, const FString& Details = FString());

	/**
	 * @brief Checks that the placement panel shows and stays off the screen rectangle of what is being placed.
	 * Skipped (logged) when nothing could be projected, as in a run without a viewport.
	 * @param Controller The player controller whose construction preview owns the panel.
	 * @param Context Suffix of the check names (preview, trench).
	 */
	void CheckPlacementPanelClear(const ACPPController& Controller, const FString& Context);

	/** @brief Counts this frame's placement panel against what it keeps clear of; CheckPlacementPanelClear reports. */
	void SamplePlacementPanel(const ACPPController& Controller);

	// Frames sampled by SamplePlacementPanel since the last CheckPlacementPanelClear.
	FFieldDefenseTestPanelSamples M_PlacementPanelSamples;

	// -FieldDefenseCapture: when the mouse-phase preview reached its spot and its picture was asked for; the click
	// waits a moment so the picture shows the preview and its placement panel, not the placed pit.
	float M_PreviewCaptureSeconds = -1.f;

	/** @brief Logs what lies along a trench run straight out of the anchor, for a plan that came out empty. */
	void LogTrenchPathObstacles(const UFieldTrenchAnchorComponent& AnchorComponent, const int32 AnchorIndex,
	                            const FString& Label) const;

	// -FieldDefenseCapture=<folder>: screenshots (with UI) of the key moments, for a run in a visible window.
	FString M_CaptureDirectory;
	TArray<TPair<float, FString>> M_PendingCaptures;
	// After the result the run waits for its last screenshots before it exits.
	bool bM_IsExitPending = false;
	int32 M_ExitFramesLeft = 0;

	/**
	 * @brief Queues a screenshot of a moment when captures are on.
	 * @param MomentName The file name of the picture.
	 * @param FocusLocation Where the camera looks; ignored when bFocusCamera is false.
	 * @param DelaySeconds How long the moment plays before the picture.
	 * @param bFocusCamera False when the camera must stay, e.g. while the cursor aims at the screen.
	 */
	void ScheduleCapture(const FString& MomentName, const FVector& FocusLocation, const float DelaySeconds,
	                     const bool bFocusCamera = true);
	void HoldCameraStill() const;
	void TakeDueCapture();
	void TickExitPending();
	void EnterPhase(const EFieldDefenseTestPhase NewPhase, const float TimeoutSeconds);
	float GetPhaseSeconds() const;
	void Finish();

	void TickWaitingForStart();
	void TickExpandingHQ();
	void TickPlanningFirstPit();
	void TickWaitingBehindUnit();
	void TickConstructing();
	void TickWaitingForFinish();

	/**
	 * @brief Unfinished pits must not search for targets (their Blueprints arm the gun in BeginPlay); built ones must.
	 * @param Pit The field defense whose turrets are checked.
	 * @param bExpectSearching True when every turret must run its target search, false when none may.
	 * @param Description Name of the check in the log.
	 */
	void CheckPitWeaponSearch(const ABuildingExpansion& Pit, const bool bExpectSearching, const FString& Description);
	void TickCancellingPlanned();
	void TickHoldingOptions();
	void TickHoldingOptions_HoldPit(UTrainerComponent& Trainer);
	// Before the hold: the pit and the harvester are both released, so the one not in training shows WAITING.
	void CheckReleasedOptionBehindOtherShowsWaiting();
	void TickHoldingOptions_CheckShortage(UTrainerComponent& Trainer);
	void TickHoldingOptions_HoldAll(UTrainerComponent& Trainer);
	void TickHoldingOptions_ReleasePit(UTrainerComponent& Trainer);

	/** @return Whether the training menu now shows the tab that holds the option, so its item widget exists. */
	bool ShowTabOfOption(const FTrainingOption& Option) const;

	/** @return The option that trains now, or a default option when nothing trains. */
	FTrainingOption GetActiveOption() const;

	/**
	 * @brief -FieldDefenseCapture: renders the option's training item in every hold / shortage look, also with a
	 * two digit count, at its own size and three times larger, to check the label is readable and never clipped.
	 */
	void WriteTrainingItemLookSnapshots(const FTrainingOption& Option);
	void CancelHoldResourceDrain();
	void TickCancellingConstructing();
	void TickLosingConstruction();
	void TickCheckingTierTwo();
	void TickPlacingWithMouse();
	class UW_TrainingItem* FindTrainingItemWidget(const FTrainingOption& Option) const;
	bool ClickTrainingItemWidget(const FTrainingOption& Option, const bool bIsLeftClick) const;
	// True in a visible window, where the machine's cursor drives the viewport and must not be taken over.
	static bool GetIsCursorOwnedByVisibleWindow();
	// The visible-window stand-in for the cursor click: plans the pit at the phase spot through the placement path.
	void PlaceMousePhasePitWithoutCursor(ACPPController& Controller, const float Now);
	/** @return Whether the world location is on screen; the viewport then has its cursor there. */
	bool MoveViewportCursorTo(const FVector& WorldLocation);
	void SendViewportLeftButton(const bool bIsPressed) const;
	static void SetSyntheticCursorMovesEnabled(const bool bEnabled);
	void SpawnTierTwoBuilding();
	/** @brief Cancels the last queued item of the option the way a right click on a paused queue does. */
	bool CancelLastQueuedPit(const FTrainingOption& Option) const;
	int32 GetResourceAmount(const ERTSResourceType Resource) const;
	void TickPlanningAhead();
	void TickWaitingForNextConstruction();
	void TickCheckingOwnerDeath();
	void TickLayingTrench();
	void TickLayingAnchoredTrench();
	// FieldDefenseMGTowerTest.cpp
	void TickBuildingMGTower();
	void TickMGTower_WaitForConstruction();
	void TickMGTower_PauseHoldsDeploy();
	void TickMGTower_CancelSecond();
	void TickMGTower_CheckBuilt();
	void TickMGTower_SpawnEnemyBehindHQ();
	void TickMGTower_WatchFiringOverHQ();
	void EndMGTowerFiringStep();
	// Puts the view on a camera beside the tower, looking at LookAt; restored to the pawn by RestoreMGTowerView.
	void AimMGTowerSideCamera(const FVector& LookAt, const FVector& CameraLocation);
	void RestoreMGTowerView() const;
	static void GetMGTowerEnemyHealth(class ASquadController& Squad, int32& OutSoldiers, float& OutHealth);
	// The tower's deploy (VAT) mesh component, or null while it has none.
	static UStaticMeshComponent* FindMGTowerDeployMesh(const ABuildingExpansion& Tower);
	static float GetMGTowerDeployProgress(const ABuildingExpansion& Tower);
	// FieldDefenseSupplyCraneTest.cpp
	void TickBuildingSupplyCrane();
	/** @brief Crane phase step 0: the Economy tab slot, the Gamma Facility requirement and the spawn of one. */
	void TickSupplyCrane_CheckLockAndSpawnGamma(UTrainerComponent& Trainer);
	/**
	 * @brief The built crane's queue: the HQ's field defense tabs, no rally point, shown when the crane is selected,
	 * and a pit planned from its menu lands in its queue, not the HQ's.
	 * @param Crane The built crane.
	 * @param HqTrainer The HQ's queue, to compare the tabs with.
	 */
	void TickSupplyCrane_CheckCraneQueueAndPlanPit(ABuildingExpansion& Crane, const UTrainerComponent& HqTrainer);
	/** @return Whether the crane's menu click and a placement planned the pit in the crane's queue; OutSpot is its spot. */
	bool PlanPitFromCraneMenu(UTrainerComponent& CraneTrainer, FVector& OutSpot);
	void TickSupplyCrane_WaitForCranePitBuilt(UTrainerComponent& HqTrainer);
	void TickSupplyCrane_WaitForRigRestThenKillCrane(UTrainerComponent& HqTrainer);
	void TickSupplyCrane_CheckCraneDeathCleanup(const UTrainerComponent& HqTrainer);
	// FieldDefenseTrenchEndJoinTest.cpp
	void TickLayingJoinedTrenches();
	/**
	 * @brief Starts a trench along M_TrenchPath with the test cursor: picked, clicked at the path's first point.
	 * @return Whether the trench is being drawn.
	 */
	bool StartTestTrenchAlongPath(ACPPController& Controller, UTrainerComponent& Trainer,
	                              UFieldTrenchPlacementComponent& Placement);
	/** @return Whether the test cursor reached the end of M_TrenchPath; moves it one step along. */
	bool MoveTestCursorAlongPath(UFieldTrenchPlacementComponent& Placement);
	/** @return The trench the confirming click at the end of M_TrenchPath built; it is dug fast and for free. */
	ARTSFieldTrench* ConfirmTestTrench(ACPPController& Controller, UFieldTrenchPlacementComponent& Placement);
	/** @return How many End pieces of the trench lie on the anchor's port. */
	static int32 CountCapsOnAnchor(const ARTSFieldTrench& Trench, const FFieldTrenchAnchorHandle& Anchor);
	FTrenchEndJoinTestState M_EndJoin;
	// FieldDefenseTrenchSideJoinTest.cpp
	void TickLayingSideJoinedTrenches();
	/** @brief Lays the long trench, the trench drawn onto its side and the one that makes the junction a crossing. */
	void TickSideJoin_DugTrench(ACPPController& Controller, UTrainerComponent& Trainer,
	                            UFieldTrenchPlacementComponent& Placement);
	/** @brief Removes and sells what was joined, then joins a trench of which nothing is dug yet. */
	void TickSideJoin_LettingGoAndPlanned(ACPPController& Controller, UTrainerComponent& Trainer,
	                                      UFieldTrenchPlacementComponent& Placement);
	/** @brief Checks the side join the placement shows: its junction ghost, and that the host finds the same join. */
	void CheckShownSideJoin(const UFieldTrenchPlacementComponent& Placement, const ARTSFieldTrench* Joined,
	                        const EFieldTrenchPiece Junction, const FString& Description);
	/**
	 * @brief Gives the shown plan to the check a match's host makes of a guest's order, which only gets the path, and
	 * checks that it lays the same trench from the same side. Nothing is built.
	 */
	void CheckHostLaysTheSameTrench(const UFieldTrenchPlacementComponent& Placement, const FString& Description);
	/** @brief Checks that the junction gives soldiers cover and lets vehicles over, like pieces that were dug. */
	void CheckJunctionIsUsable(const ARTSFieldTrench& Trench, const EFieldTrenchPiece Junction, const FString& Description);
	/** @brief Checks that a match's host finds every side join a guest is shown on its own, rounded copy of the trench. */
	void CheckGuestSideJoinsAreFound(const ARTSFieldTrench& Joined, const FString& Description);
	/**
	 * @brief Checks that every port of every piece lies on exactly one port of another piece that faces it, so there is
	 * no hole, no loose end and no piece laid over another.
	 */
	void CheckTrenchesAreClosed(const TArray<TWeakObjectPtr<ARTSFieldTrench>>& Trenches, const FString& Description);
	/** @return Whether the picture had time to be taken; asks for it on the first call. */
	bool TakeSideJoinPicture(const FString& PictureName, const FVector2D& Centre);
	FVector GetOnTestGround(const FVector2D& Point);
	FTrenchSideJoinTestState M_SideJoin;

	// FieldDefenseTrenchLinkTest.cpp
	void TickLayingLinkedTrenches();
	void StartLinkTestTrench(ACPPController& Controller, UTrainerComponent& Trainer,
	                         UFieldTrenchPlacementComponent& Placement, const int32 TestIndex);
	void ShowAndConfirmLinkTestTrench(ACPPController& Controller, UFieldTrenchPlacementComponent& Placement,
	                                  const int32 TestIndex);
	void WaitForLinkTestTrench(const int32 TestIndex);
	void TickLettingLinksGo();
	// Plans links between random ports, without a trench.
	void CheckClosingSolver();
	void CheckShiftSolver();
	/** @return A short drag from the end of a trench to beside its line, in centimetres along and beside the first. */
	TArray<FVector2D> GetShiftTestPath() const;
	void CheckShownLink(const UFieldTrenchPlacementComponent& Placement, const int32 TestIndex);
	void CheckHostLaysTheSameLink(const UFieldTrenchPlacementComponent& Placement, const FString& Name);
	void CheckConfirmedLink(const ARTSFieldTrench& Link, const FString& Name);
	FVector GetLinkTestPoint(const FVector2D& AlongAndSide);
	void SpawnLinkTestPort(const FVector2D& DragPoint, const float YawFromAlong);
	void CheckLinkSearchTime();
	FTrenchLinkTestState M_Link;

	// FieldDefenseTrenchJunctionTest.cpp; uses the state of the link test and the checks of the side join test.
	void TickLayingTrenchJunctions();
	/** @brief Plans junctions at random places of a trench, the way a guest and the host of a match both do. */
	void CheckJunctionSolver();
	void CheckBankCutSolver();
	/** @brief Opens both outsides of a corner after each other: a T first, then a crossing. */
	void CheckCornerOpenedTwice();
	/** @brief Checks that the planner's ports of every piece are those of the kit the models were made with. */
	void CheckKitMatchesManifest();
	void DigJunctionBaseTrenches();
	void StartJunctionTestBranch(ACPPController& Controller, UTrainerComponent& Trainer,
	                             UFieldTrenchPlacementComponent& Placement, const int32 BranchIndex);
	void ShowAndConfirmJunctionTestBranch(ACPPController& Controller, UFieldTrenchPlacementComponent& Placement,
	                                      const int32 BranchIndex);
	void WaitForJunctionTestBranch(const int32 BranchIndex);
	void CheckCutBanksAreShown();
	/** @brief Destroys a branch and sells two junctions; every trench has to close itself. */
	void TickLettingJunctionsGo();
	void SellJunctionOfTestTrench(ARTSFieldTrench& Trench, const EFieldTrenchPiece Junction);
	// FieldDefenseTrenchCrossingTest.cpp; uses the state of the link test and the checks of the side join test.
	void TickLayingCrossingTrenches();
	void DigCrossingBaseTrenches();
	void StartCrossingTestDrag(ACPPController& Controller, UTrainerComponent& Trainer,
	                           UFieldTrenchPlacementComponent& Placement);
	void CheckShownCrossings(const UFieldTrenchPlacementComponent& Placement, const FString& Name);
	/** @brief Moves the mouse back to where the drag started, and there again. */
	void TickCrossingTakenBack(UFieldTrenchPlacementComponent& Placement);
	void FinishCrossingTestDrag(ACPPController& Controller, UFieldTrenchPlacementComponent& Placement);
	/** @brief Lays the shown parts from their paths, one after the other, as the host of a match does. */
	void LayCrossingAsHost(ACPPController& Controller, UFieldTrenchPlacementComponent& Placement, const FString& Name);
	void WaitForCrossingTestTrenches();
	/** @brief Sells a Cross and removes a part of a drag; every trench has to close itself. */
	void TickLettingCrossingsGo();
	int32 M_CrossingTestIndex = 0;
	// Confirmed by the last click, and not yet among the trenches of the link test.
	TArray<TWeakObjectPtr<ARTSFieldTrench>> M_CrossingParts;
	// What the drag crosses, and the junction it gets there.
	TArray<TPair<TWeakObjectPtr<ARTSFieldTrench>, EFieldTrenchPiece>> M_ShownCrossings;
	// The base trenches before anything joined them.
	TArray<TArray<FFieldTrenchPiecePlacement>> M_JunctionBasePieces;
	FSupplyCraneQueueTestState M_SupplyCraneQueue;
	FMGTowerTestState M_MGTower;
	// FieldDefenseTrenchMouseTest.cpp
	void TickLayingTrenchWithMouse();
	/** @brief The real-mouse trench phase until the trench is confirmed: pit, menu click, hover, first click, drawing. */
	void TickMouseTrench_LayingOut(ACPPController& Controller, UFieldTrenchPlacementComponent& Placement);
	/** @brief The real-mouse trench phase after the confirm: digging, captures, the wire hold and the control hold. */
	void TickMouseTrench_AfterConfirm(ACPPController& Controller, UTrainerComponent& Trainer);
	/**
	 * @brief Presses the viewport's left button where the cursor is and keeps it down past the marquee hold time.
	 * @param Controller The player controller whose HUD draws the marquee.
	 * @param bExpectMarquee Whether this hold must start a marquee (the control hold) or must not.
	 * @param Description Name of the check made just before the button is released.
	 * @return True once the hold is over and the button was released.
	 */
	bool HoldLeftButtonPastMarqueeTime(ACPPController& Controller, const bool bExpectMarquee, const FString& Description);
	/** @return What is wrong with the mesh's distance field volume (logged), empty when it is fine or has none. */
	static FString GetDistanceFieldProblem(const UStaticMesh& Mesh, const class FStaticMeshRenderData& RenderData);
	/** @brief Checks that every piece of the trench is shown with a mesh whose every LOD has vertices to draw. */
	void CheckTrenchPiecesDrawable(const ARTSFieldTrench& Trench, const FString& Context);
	/** @brief Logs the distance field volumes of a Soviet piece and a pit neck, which draw fine, for comparison. */
	void LogReferenceDistanceFields();
	/** @return How many units the player has selected. */
	static int32 CountSelectedUnits(const ACPPController& Controller);
	/**
	 * @brief Points the camera at the location at the default zoom, as far out as the camera goes, or at a set zoom.
	 * @param FocusLocation Where the camera looks.
	 * @param bMaximumZoomOut Zoom out to the camera's limit.
	 * @param CustomZoomLevel Spring arm length to use instead; ignored when not positive.
	 */
	void AimCaptureCamera(const FVector& FocusLocation, const bool bMaximumZoomOut,
	                      const float CustomZoomLevel = -1.f) const;
	// When the held left button went down, negative while it is up.
	float M_LeftButtonDownSeconds = -1.f;
	int32 M_SelectedUnitsBeforeHold = 0;
	/** @brief Checks that a planned trench starts on the anchor's port, without a start cap, and ends with one. */
	void CheckPlanStartsOnAnchor(const FFieldTrenchAnchorHandle& Anchor, const TArray<FFieldTrenchPiecePlacement>& Plan,
	                             const FString& Description);
	/** @brief Checks that a planned trench has no corner and no piece lying back on an earlier one (no knot). */
	void CheckPlanDoesNotFoldBack(const TArray<FFieldTrenchPiecePlacement>& Plan, const FString& Description);
	/**
	 * @brief Checks that a visible sphere floats over the anchor, larger when the trench shown is joined to it,
	 * and that no other anchor's sphere claims the join.
	 */
	void CheckAnchorMarker(const UFieldTrenchPlacementComponent& Placement, const FFieldTrenchAnchorHandle& Anchor,
	                       const bool bIsJoinedExpected, const FString& Description);
	/** @brief Places the Breakthrough bunkers beside the pit's spot, facing the HQ, as a level designer would. */
	void SpawnTestBunkers();
	/** @brief Checks each placed bunker's anchors against its socket table and lists them for the trenches. */
	void CollectBunkerAnchors();
	// The Breakthrough bunkers placed by the anchor test, their anchors, and the trench laid from each anchor.
	TArray<TWeakObjectPtr<AActor>> M_TestBunkers;
	TArray<FFieldTrenchAnchorHandle> M_BunkerAnchors;
	TArray<TWeakObjectPtr<ARTSFieldTrench>> M_BunkerTrenches;
	int32 M_BunkerAnchorIndex = 0;
	bool GetIsNeckShown() const;
	/** @brief Sells the anchored trench's piece on the pit: the anchor goes free, the neck hides, the rest is capped. */
	void CheckSellingAnchoredPiece();
	/** @return Whether a TrenchNeck mesh of the actor is visible, i.e. a dug trench is joined to its anchor. */
	static bool GetIsNeckShownOn(const AActor* AnchorOwner);

	void TickDiggingEnemyBaseTrenches();
	/** @return Whether flat ground for the test base was found away from the HQ; sets M_EnemyBaseCentre. */
	bool FindEnemyTestBaseCentre();
	/** @brief Places each Soviet pit on a ring round the test base as the AI's, with its anchor facing the centre. */
	void SpawnSovietTestPits();
	/** @brief Checks each Soviet pit's anchor (owned by the AI, on its socket) and lists it. */
	void CollectSovietPitAnchors();
	/** @brief Fast settings, the test base, then the strategic AI's start, which starts the digging. */
	void StartEnemyBaseTrenches();
	/** @return Whether every piece of the trench shows a mesh of the Soviet kit. */
	static bool GetAreAllPiecesSovietKit(const ARTSFieldTrench& Trench);
	/** @return Whether every piece of the trench shows a mesh of the German kit (SM_FieldTrench_*). */
	static bool GetAreAllPiecesGermanKit(const ARTSFieldTrench& Trench);
	/** @brief Counts the pieces the AI planned but has not dug, and how many of them were shown. */
	void WatchHiddenPlannedPieces();
	/** @return Whether every pit anchor is claimed, the arc has been tried and every AI trench is dug. */
	bool GetAreEnemyTrenchesDug() const;
	void CheckEnemyBaseTrenches();
	/** @brief A trench of the HQ's Barriers tab stays German while the AI digs Soviet ones. */
	void CheckDefaultKitIsGerman(ACPPController& Controller, UTrainerComponent& Trainer,
	                             UFieldTrenchPlacementComponent& Placement);
	// The Soviet pits placed by the enemy trench test and their anchors.
	TArray<TWeakObjectPtr<AActor>> M_SovietPits;
	TArray<FFieldTrenchAnchorHandle> M_SovietPitAnchors;
	int32 M_SovietPitIndex = 0;
	FVector M_EnemyBaseCentre = FVector::ZeroVector;
	int32 M_EnemyPlannedPiecesSeen = 0;
	int32 M_EnemyPlannedPiecesShown = 0;
	TWeakObjectPtr<UFieldTrenchAnchorComponent> M_TestAnchor;
	int32 M_TrenchPieceCountBeforePitLoss = 0;
	/** @return Where along the path the given distance from its start lies. */
	static FVector GetPointAlongPath(const TArray<FVector>& Path, const float Distance);
	static float GetPathLength(const TArray<FVector>& Path);
	int32 CountFieldTrenches() const;

	TArray<FVector> M_TrenchPath;
	float M_TrenchCursorDistance = 0.f;
	int32 M_RadixiteBeforeTrench = 0;
	int32 M_ExpectedTrenchRadixite = 0;
	int32 M_TrenchCountBeforeCancel = 0;
	UPROPERTY()
	TWeakObjectPtr<ARTSFieldTrench> M_TestTrench;

	bool FindHQ();
	void LogHQStatus(const ANomadicVehicle& HQ, const UTrainerComponent* Trainer);
	void GivePlayerResources() const;
	void KeepHQAnimating() const;
	void CheckLayoutAndRequirements();
	void CheckInclineOnSlab(const FVector& Spot);

	ACPPController* GetController() const;
	URTSRequirement* GetRequirementTemplate(const FTrainingOption& Option) const;
	FTrainingQueueItem MakeQueueItem(const FTrainingOption& Option) const;
	bool StartPlacing(const FTrainingOption& Option);
	bool FindValidSpot(FVector& OutSpot) const;
	bool GetGroundAt(const FVector2D& Location2D, FVector& OutGround) const;
	bool PlacePitAtValidSpot(FVector& OutSpot, const FTrainingOption& Option);
	int32 GetQueuedCount(const FTrainingOption& Option) const;
	ABuildingExpansion* FindPitNear(const FVector& Spot) const;
	AStaticPreviewMesh* FindPreviewNear(const FVector& Spot) const;

	/**
	 * @brief The footprint just planned at the spot must follow its mesh: its visible silhouette inside the footprint
	 * up to the slivers it leaves out, and no tile row past the mesh's edge.
	 * @param Spot Where the field defense was planned.
	 * @param Label Check name.
	 */
	void CheckFootprintFitsMesh(const FVector& Spot, const FString& Label);

	/** The built pit takes up exactly the tiles its planned preview showed and reserved, by the grid overlay's rule. */
	void CheckBuiltPitTakesUpPlannedTiles(const ABuildingExpansion& Pit);
};
