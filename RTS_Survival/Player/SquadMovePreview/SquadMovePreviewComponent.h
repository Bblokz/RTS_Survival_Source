#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RTS_Survival/Player/SquadMovePreview/SquadMovePlanner.h"
#include "RTS_Survival/Player/SquadMovePreview/SquadMovePreviewStances.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#if RTS_WITH_MAP_TESTS
#include "RTS_Survival/Player/SquadMovePreview/Tests/SquadMovePreviewTestScenario.h"
#endif
#include "SquadMovePreviewComponent.generated.h"

class ASquadController;
class ASquadUnit;
class URTSCoverFinderWorldSubsystem;

/** What the player controller knows this frame that decides whether and where a squad move is previewed. */
struct FSquadMovePreviewInput
{
	// Squads currently selected; only read during the call.
	const TArray<ASquadController*>* SelectedSquads = nullptr;

	// True when squads are the only thing selected and no other cursor mode (building, ability) is active.
	bool bSquadsOnlyMoveContext = false;

	// False when the cursor is over the UI, the sky, or an actor that a click would target instead of move to.
	bool bCursorOnMoveGround = false;
	FVector CursorLocation = FVector::ZeroVector;

	// False when the cursor ray hit nothing, so CursorLocation says nothing about how far the arrow is pulled.
	bool bCursorHit = false;

	// Set while the player drags the rotation arrow: the squads then stay where the drag began and turn with it.
	bool bFacingChosenByPlayer = false;
	FVector ChosenAnchorLocation = FVector::ZeroVector;
	FRotator ChosenRotation = FRotator::ZeroRotator;
};

/** One soldier of the previewed selection, parallel to the positions of the current plan. */
struct FSquadMovePreviewUnit
{
	TWeakObjectPtr<ASquadUnit> SquadUnit;
	int32 SquadIndex = 0;
};

/** Remembers what the plan on screen was built from, so it is only rebuilt when something relevant changed. */
struct FSquadMovePreviewRefreshState
{
	FVector Anchor = FVector::ZeroVector;
	FVector Facing = FVector::ForwardVector;
	double PlannedAtWorldSeconds = 0.0;
	float TrenchSpreadDragLength = 0.0f;
	uint32 SelectionHash = 0;
	bool bFacingChosenByPlayer = false;
	bool bHasPlan = false;
};

/**
 * The rotation arrow drag the preview last saw. The move order is given after the arrow is released, so it reads
 * the pull length from here to spread the soldiers along a trench exactly as the preview did.
 */
struct FSquadMovePreviewDragSpread
{
	FVector Anchor = FVector::ZeroVector;
	// Zero while no arrow is dragged.
	float DragLength = 0.0f;
};

/**
 * @brief Shows where every soldier of the selected squads would go for the current cursor position, as a stance
 * mesh per soldier, and issues that exact plan when the player gives the move order. Only active while squads
 * are the whole selection.
 * The player controller calls UpdatePreview every tick and TryIssuePlannedMove from its move order.
 */
UCLASS()
class RTS_SURVIVAL_API USquadMovePreviewComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	USquadMovePreviewComponent();

	/**
	 * @brief Replans when the cursor, facing or selection changed enough, and shows the plan as stance meshes.
	 * @param Input This frame's selection, cursor and rotation-arrow state from the player controller.
	 */
	void UpdatePreview(const FSquadMovePreviewInput& Input);

	// What UpdatePreview does once it knows the map test is not showing a preview of its own.
	void ApplyPreviewInput(const FSquadMovePreviewInput& Input);

	/**
	 * @brief Sends the selected squads to freshly planned per-soldier positions instead of formation slots.
	 * @param SelectedSquads Squads to move; must be the whole selection.
	 * @param MoveLocation Ground location of the order.
	 * @param bFacingChosenByPlayer Whether the rotation arrow gave a facing for this order.
	 * @param ChosenRotation The arrow's rotation when it was used.
	 * @param bQueueCommand True to append to the squads' command queues instead of replacing them.
	 * @param OutIssuedCommandCount Number of squads that accepted the move.
	 * @param bAttackMove True to order an attack move instead of a regular move.
	 * @return False when these squads cannot be planned, so the caller must use the regular formation move.
	 */
	bool TryIssuePlannedMove(
		const TArray<ASquadController*>& SelectedSquads,
		const FVector& MoveLocation,
		bool bFacingChosenByPlayer,
		const FRotator& ChosenRotation,
		bool bQueueCommand,
		uint32& OutIssuedCommandCount,
		bool bAttackMove = false);

	/**
	 * @brief Plans positions for squads without touching the plan that is on screen.
	 * @param Squads Squads to plan for.
	 * @param Anchor Ground location the squads are sent to.
	 * @param bFacingChosenByPlayer Whether Facing is an explicit choice that cover must protect against.
	 * @param Facing Wanted facing; ignored unless chosen by the player, then derived from the walking direction.
	 * @param OutUnits The soldiers that were planned for, parallel to OutPlan.UnitPositions.
	 * @param OutPlan Resulting positions.
	 * @param TrenchSpreadDragLength Length of the dragged rotation arrow; above zero it spreads the soldiers along
	 * a trench at the anchor.
	 * @return False when the squads cannot be planned (not all plain infantry squads, or no soldiers).
	 */
	bool BuildPlanForSquads(
		const TArray<ASquadController*>& Squads,
		const FVector& Anchor,
		bool bFacingChosenByPlayer,
		const FVector& Facing,
		TArray<FSquadMovePreviewUnit>& OutUnits,
		FSquadMovePlan& OutPlan,
		float TrenchSpreadDragLength = 0.0f);

	/** The shape picked in the formation picker; squads-only moves place their squads in the same shape. */
	void SetFormationShape(EFormation FormationShape);

	/** @return True when every squad is plain infantry outside cargo, which is what the planner supports. */
	static bool GetCanPlanForSquads(const TArray<ASquadController*>& Squads);

	const FSquadMovePlan& GetCurrentPlan() const { return M_CurrentPlan; }
	bool GetIsPreviewVisible() const { return M_RefreshState.bHasPlan; }
	const FSquadMovePreviewStances& GetStances() const { return M_Stances; }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void TickComponent(
		float DeltaTime,
		ELevelTick TickType,
		FActorComponentTickFunction* ThisTickFunction) override;

private:
	FSquadMovePlan M_CurrentPlan;
	TArray<FSquadMovePreviewUnit> M_CurrentPlanUnits;
	FSquadMovePreviewRefreshState M_RefreshState;
	FSquadMovePreviewDragSpread M_DragSpread;
	FSquadMovePlannerSettings M_PlannerSettings;
	friend struct FRTSOrderExecutor;
	EFormation M_FormationShape = EFormation::RectangleFormation;

	// Facing used while the cursor sits on top of the squads, where the walking direction is undefined.
	FVector M_LastAutomaticFacing = FVector::ForwardVector;

#if RTS_WITH_MAP_TESTS
	// Map test scenario; not part of a shipping build.
	FSquadMovePreviewTestScenario M_TestScenario;
#endif

	// The stance meshes standing on the positions of the plan that is on screen.
	UPROPERTY(Transient)
	FSquadMovePreviewStances M_Stances;

	bool GetShouldReplan(
		const FSquadMovePreviewInput& Input,
		const FVector& Anchor,
		const FVector& Facing,
		uint32 SelectionHash,
		double WorldSeconds) const;
	void HidePreview();
	void UpdateDragSpread(const FSquadMovePreviewInput& Input);

	// The pull length of the arrow drag that belongs to an order at MoveLocation; zero when none does.
	float GetTrenchSpreadDragLengthForOrder(bool bFacingChosenByPlayer, const FVector& MoveLocation) const;

	/**
	 * @brief Copies the soldiers of the squads into planner units.
	 * @param Squads Squads to read.
	 * @param OutUnits Soldiers in planner order.
	 * @param OutRequest Receives the planner units and squad count.
	 * @return Average location of all gathered soldiers.
	 */
	FVector GatherPlannerUnits(
		const TArray<ASquadController*>& Squads,
		TArray<FSquadMovePreviewUnit>& OutUnits,
		FSquadMovePlanRequest& OutRequest) const;

	// Only cover that is free or already held by one of the planned soldiers may be offered to the planner.
	void GatherAvailableCoverPoints(
		const TArray<FSquadMovePreviewUnit>& Units,
		FSquadMovePlanRequest& InOutRequest) const;
	FVector ResolveFacing(
		bool bFacingChosenByPlayer,
		const FVector& Facing,
		const FVector& UnitsCentre,
		const FVector& Anchor);
	/**
	 * @brief Puts the soldiers without cover on the navmesh.
	 * @param FloorPlace Where the squads were sent; on an upper floor of a ruin everyone stays on that floor.
	 * @param Units The planned soldiers.
	 * @param InOutPlan Plan to correct.
	 */
	void ProjectRegularPositionsToNavigation(const FVector& FloorPlace, const TArray<FSquadMovePreviewUnit>& Units,
	                                         FSquadMovePlan& InOutPlan) const;
	FVector ProjectToNavigation(const FVector& Location) const;
	uint32 BuildSelectionHash(const TArray<ASquadController*>& Squads) const;
};
