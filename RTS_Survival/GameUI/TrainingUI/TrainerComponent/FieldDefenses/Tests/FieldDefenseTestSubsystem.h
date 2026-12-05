// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingOptions/TrainingOptions.h"

#include "RTS_Survival/Buildings/FieldTrench/Anchors/FieldTrenchAnchorComponent.h"
#include "FieldDefenseTestSubsystem.generated.h"

class ABuildingExpansion;
class ARTSFieldTrench;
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
	// -FieldDefenseValidateTrenchAnchor: a Pak 40 pit is built; a trench started near its anchor joins it and opens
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
	// Pak 40 pit's anchor, drawn and confirmed while the button is held past the marquee time (no marquee may start),
	// dug, and its pieces must have every LOD drawable. A barbed wire hold and a control hold without any line
	// placement (which must start the marquee) follow. Captures at the default and the farthest zoom.
	LayingTrenchWithMouse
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
class RTS_SURVIVAL_API UFieldDefenseTestSubsystem : public UTickableWorldSubsystem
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
};
