// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Buildings/FieldTrench/FieldTrenchLayout.h"

class ARTSFieldTrench;

/** @brief One piece of an existing trench as the side join solver sees it. */
struct FFieldTrenchSideJoinPiece
{
	FFieldTrenchPiecePlacement Placement;
	// Off for a piece that has to stay: one that is being dug, or that carries a trench position.
	bool bIsReplaceable = false;
	// Dug pieces are only replaced together with dug pieces, planned ones with planned ones.
	bool bIsBuilt = false;
};

/**
 * @brief How an existing trench opens its side for another trench: a stretch of its straights goes and a junction with
 * shorter straights around it takes exactly the same ground, a bend or a corner gets a branch, or one of its Tees
 * becomes a Cross.
 */
struct FFieldTrenchSideJoinPlan
{
	TArray<int32> RemovedPieceIndices;
	// In order along the trench. One port of the junction piece among them is the branch, see BranchPort.
	TArray<FFieldTrenchPiecePlacement> NewPieces;
	int32 JunctionIndex = INDEX_NONE;
	// Where the joining trench's first piece goes, pointing away from the trench that is joined.
	FFieldTrenchOpenPort BranchPort;
	// Where the branch meets the centreline of the trench that is joined.
	FVector2D Centre = FVector2D::ZeroVector;
	// Square to the trench that is joined, to the side the branch is on, whichever way it leans.
	FVector2D OutOfTrench = FVector2D::ZeroVector;

	const FFieldTrenchPiecePlacement* GetJunction() const
	{
		return NewPieces.IsValidIndex(JunctionIndex) ? &NewPieces[JunctionIndex] : nullptr;
	}
};

/** @brief The side of a trench that another trench joins; the opening is only made when digging is confirmed. */
struct FFieldTrenchSideJoin
{
	TWeakObjectPtr<ARTSFieldTrench> JoinedTrench;
	FFieldTrenchSideJoinPlan Plan;
	// Ground height at the branch port.
	float Height = 0.0f;

	bool IsSet() const { return JoinedTrench.IsValid() && Plan.GetJunction() != nullptr; }
	void Reset() { *this = FFieldTrenchSideJoin(); }

	bool operator==(const FFieldTrenchSideJoin& Other) const
	{
		return JoinedTrench == Other.JoinedTrench && Plan.JunctionIndex == Other.Plan.JunctionIndex &&
			Plan.BranchPort.Location.Equals(Other.Plan.BranchPort.Location) &&
			Plan.BranchPort.Yaw == Other.Plan.BranchPort.Yaw;
	}
};

/**
 * @brief Finds where a trench can take a junction (or turn a Tee into a Cross) for a trench that joins its side.
 * Pure geometry in the ground plane, and the same for the ghost the player sees, the trench that is dug and the host
 * that checks a client's order: a plan made at the branch port of an earlier plan is that plan again.
 */
namespace FieldTrenchSideJoin
{
	/**
	 * @brief Puts the junction as near to a point as the trench allows; one that suits the way the joining trench
	 * comes in may lie a little further than one that does not.
	 * @param Pieces The trench that is joined.
	 * @param Location Where the joining trench meets it, such as the ground under the mouse.
	 * @param TowardsLocation The branch opens to the side of the trench this lies on. Well away from Location it also
	 * says which way the joining trench goes: a slanted one gets a slanted branch.
	 * @param MaximumDistanceCm The middle of the junction lies no further from Location than this.
	 * @return Unset when nothing within reach has room for a junction.
	 */
	RTS_SURVIVAL_API TOptional<FFieldTrenchSideJoinPlan> PlanNear(
		const TArray<FFieldTrenchSideJoinPiece>& Pieces,
		const FVector2D& Location,
		const FVector2D& TowardsLocation,
		float MaximumDistanceCm);

	/**
	 * @brief Makes the plan again whose branch port lies at a point.
	 * @return Unset when the trench has no room for that junction (any more).
	 */
	RTS_SURVIVAL_API TOptional<FFieldTrenchSideJoinPlan> PlanAtBranchPort(
		const TArray<FFieldTrenchSideJoinPiece>& Pieces,
		const FVector2D& BranchPortLocation);

	/**
	 * @brief The trench as it will be once a plan is carried out, for a second trench end that joins it as well.
	 * @param InOutPieces The pieces the plan was made for.
	 */
	RTS_SURVIVAL_API void ApplyPlan(
		const FFieldTrenchSideJoinPlan& Plan,
		TArray<FFieldTrenchSideJoinPiece>& InOutPieces);
}
