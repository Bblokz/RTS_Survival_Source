#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Navigation/CoverFinder/CoverFinderTypes.h"
#include "RTS_Survival/Player/Formation/FormationTypes.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnitPlannedPosition.h"

/** Distances that shape a squad move plan; one copy is shared by the preview and the issued order. */
struct FSquadMovePlannerSettings
{
	// Shoulder-to-shoulder distance between soldiers that stand in the open.
	float RegularUnitSpacing = 130.0f;
	float RegularRowSpacing = 150.0f;
	int32 MaximumRegularUnitsPerRow = 5;

	// A squad in the open forms a block this many times wider than deep, measured in soldiers.
	float RegularBlockWidthToDepthRatio = 1.5f;

	// Free ground between the blocks of neighbouring squads, sideways and front to back.
	float SquadGap = 220.0f;

	// Widest row of squads in the spear shapes; the same numbers the mixed formation uses for its units.
	int32 SpearSquadsPerRow = 5;
	int32 ThinSpearSquadsPerRow = 3;

	// The semi circle starts with this many squads and adds two per arc behind it.
	int32 SemiCircleFirstArcSquads = 3;
	// Each squad further from the middle of an arc turns this much further outward.
	float SemiCircleFanDegreesPerSquad = 20.0f;
	float MaximumSemiCircleFanDegrees = 60.0f;

	// Two planned positions are never closer than this, whatever their type.
	float MinimumSlotSpacing = 75.0f;

	// Cover further from a squad's anchor than this is ignored; it grows with the squad so every soldier can fit.
	float CoverSnapBaseRadius = 400.0f;
	float CoverSnapRadiusPerUnit = 50.0f;
	float MaximumCoverSnapRadius = 800.0f;

	// With a facing chosen by the player, cover must protect against that direction by at least this dot product.
	float MinimumChosenFacingAlignment = 0.2f;

	// Extra distance charged to cover that faces away from the squad's facing, so near-side cover wins ties.
	float FacingMisalignmentPenalty = 200.0f;

	// Distance credited to cover already used by the previous plan, so small mouse moves do not reshuffle soldiers.
	float PreviousPlanBonus = 60.0f;

	// Distance credited to the cover point whose soldier crews an emplacement (the spot behind a trench position's
	// gun), so the plan mans the gun before it fills the plain cover around it.
	float EmplacementOperatorBonus = 500.0f;

	// Soldiers without cover line up this far behind the ones that found some.
	float RegularBehindCoverDistance = 180.0f;

	// Trench spread: the rotation arrow dragged from a trench spreads the soldiers along it, the further the pull,
	// the wider. A firing step must lie this close to where the drag began for the spread to apply.
	float TrenchSpreadStartRadius = 250.0f;

	// Same ratio as the arrow formation of vehicles: the line reaches as far to either side as the arrow is long.
	float DragLengthToTrenchSpreadWidth = 2.0f;

	// Two firing steps of the same trench wall are neighbours up to this far apart; joined trench pieces included.
	// A wall has a step every 125 cm; beside a trench position two far-wall steps are cleared, a 375 cm gap.
	float TrenchChainLinkDistance = 400.0f;

	// Neighbouring steps must face this alike (dot product), so the chain follows one wall through bends and never
	// jumps to the far wall, whose steps face the other way.
	float TrenchChainNormalSimilarity = 0.5f;

	// Distance charged to a step on the wall that faces away from the arrow, so the drag direction picks the wall.
	float TrenchWallFacingPenalty = 200.0f;

	// Trench length one soldier is assumed to need when finding enough steps for a short drag.
	float TrenchSpreadLengthPerSoldier = 150.0f;

	// Bounds the cover query of a long drag.
	float MaximumTrenchSpreadQueryRadius = 6000.0f;
};

/** One selected soldier; its index in the request is its index in the resulting plan. */
struct FSquadMovePlannerUnit
{
	int32 SquadIndex = 0;
	FVector Location = FVector::ZeroVector;
};

/** Everything the planner needs, copied out of the world so planning itself touches no actors. */
struct FSquadMovePlanRequest
{
	// Ground location under the cursor, or where the rotation arrow was started.
	FVector Anchor = FVector::ZeroVector;

	// Direction the squads should face; the arrow's direction when the player dragged it.
	FVector Facing = FVector::ForwardVector;
	bool bFacingChosenByPlayer = false;

	// Shape picked in the formation picker; decides where the squads stand relative to each other.
	EFormation Formation = EFormation::RectangleFormation;

	int32 SquadCount = 0;
	TArray<FSquadMovePlannerUnit> Units;

	// Published cover near the anchor that no soldier outside the selection has reserved.
	TArray<FRTSCoverPoint> CoverPoints;

	// Trench steps near the anchor that soldiers outside the selection hold. The trench spread walks through them
	// to reach the rest of the trench but never puts a soldier on one.
	TArray<FRTSCoverPoint> TakenTrenchSteps;

	// Cover used by the plan currently on screen.
	TSet<int64> PreviousCoverPointIds;

	// Ground length of the rotation arrow while the player drags it, zero otherwise. With a trench at the anchor the
	// soldiers are spread along that trench over a length that grows with it.
	float TrenchSpreadDragLength = 0.0f;

	FSquadMovePlannerSettings Settings;
};

/** Result of planning: one position per requested soldier, and one anchor and facing per squad. */
struct FSquadMovePlan
{
	TArray<FSquadUnitPlannedPosition> UnitPositions;
	TArray<FVector> SquadAnchors;
	TArray<FVector> SquadFacings;

	// True when the soldiers were spread along the trench at the anchor instead of placed in the formation shape.
	bool bIsTrenchSpread = false;

	void Reset()
	{
		UnitPositions.Reset();
		SquadAnchors.Reset();
		SquadFacings.Reset();
		bIsTrenchSpread = false;
	}
};

/**
 * @brief Decides where every soldier of the selected squads goes for a cursor location and facing.
 * Pure value logic: the preview component feeds it copied data every time the cursor moves, and the same
 * call produces the destinations sent with the move order.
 */
struct FSquadMovePlanner
{
	/**
	 * @brief Builds positions that use nearby cover first and keep the rest of each squad together. While the
	 * rotation arrow is dragged from a trench, spreads the soldiers along that trench instead (bIsTrenchSpread).
	 * @param Request Anchor, facing, soldiers and cover candidates.
	 * @param OutPlan One position per soldier in request order, plus the anchor of each squad.
	 */
	static void BuildPlan(const FSquadMovePlanRequest& Request, FSquadMovePlan& OutPlan);

	/** @return Widest distance from the cursor at which any squad of this request may still use cover. */
	static float GetCoverQueryRadius(const FSquadMovePlanRequest& Request);

	/** @return True when a trench step, free or taken, lies close enough to the anchor for a trench spread. */
	static bool GetIsAnchorAtTrench(const FSquadMovePlanRequest& Request);

	/**
	 * @brief On a floor of a ruin the free places include the last steps of the stairs beside it. Who stands there blocks the
	 * way up, so they are taken only when the floor itself is full.
	 * @param FreePlaces Places somebody can still stand on; at least one.
	 * @param Wanted Where the formation would put him.
	 * @param FloorHeight Height of the place that was clicked.
	 */
	static FVector ChoosePlaceOnFloor(const TArray<FVector>& FreePlaces, const FVector& Wanted, double FloorHeight);
};
