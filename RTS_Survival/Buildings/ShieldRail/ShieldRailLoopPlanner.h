// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "ShieldRailDetour.h"
#include "ShieldRailLoopOutline.h"
#include "ShieldRailNetwork.h"
#include "ShieldRailTypes.h"

/** @brief A side of a loop after a look at the ground: the part that is laid, or why nothing is. */
struct FShieldRailPlannedSide
{
	// The part that is laid, with its heights; the whole side when it is dropped.
	FShieldRailCurve Curve;
	TArray<int32> RegionIds;
	bool bIsKept = false;
	EShieldRailRefusal DropReason = EShieldRailRefusal::None;
};

/**
 * @brief Decides which sides of a group's loop can be laid. A side bends round what is in its way,
 * or is laid further out over its whole length. One that stays blocked or is too steep goes, or keeps the part that still
 * hangs on the rest; a region that would lose its last side keeps a spur.
 */
class FShieldRailLoopPlanner
{
public:
	/**
	 * @param Group Regions that touch.
	 * @param Terrain The ground.
	 * @param BlockedAreas Everything that is in the way, the platforms of other groups included.
	 * @param Network Track that is there already; new sides meet it at its height.
	 */
	FShieldRailLoopPlanner(
		const TArray<FShieldRailRegion>& Group, const FShieldRailTerrain& Terrain,
		const TArray<FShieldRailObstacle>& BlockedAreas, const FShieldRailNetwork& Network);

	TArray<FShieldRailPlannedSide> MakePlan();

private:
	struct FSide
	{
		FShieldRailCurve Curve;
		TArray<int32> RegionIds;
		double Length = 0.0;
		int32 Nodes[2] = {INDEX_NONE, INDEX_NONE};
		// Length at each end that only the bend round the corner uses.
		double CornerRooms[2] = {0.0, 0.0};
		bool bIsCornerBlocked[2] = {false, false};
		// Length at each end that has to stay straight for the bends there.
		double LockedLengths[2] = {0.0, 0.0};
		// Parts that can be laid; X from, Y to.
		TArray<FVector2D> FreeParts;
		// The part that is laid, when it is kept.
		TOptional<FVector2D> Kept;
		EShieldRailRefusal Problem = EShieldRailRefusal::None;

		// Heights the ground asks for at each end of the kept part.
		double GroundNeeds[2] = {0.0, 0.0};

		bool GetReachesNode(const int32 End) const;
	};

	const TArray<FShieldRailRegion>& M_Group;
	const FShieldRailTerrain& M_Terrain;
	const TArray<FShieldRailObstacle>& M_BlockedAreas;
	const FShieldRailNetwork& M_Network;
	// Everything that is in the way of a detour, the platforms of the group included.
	FShieldRailClearances M_Clearances;
	TArray<FSide> M_Sides;
	TArray<FVector2D> M_Nodes;
	TArray<double> M_NodeHeights;

	int32 FindOrAddNode(const FVector2D& Location);
	TArray<FIntPoint> GetEndsAtNode(int32 NodeIndex) const;
	double GetOutwardYaw(const FIntPoint& End) const;
	bool GetIsCorner(int32 NodeIndex) const;
	// Whether another side that is kept runs up to the node at an end of a side.
	bool GetIsHeld(int32 SideIndex, int32 End) const;

	void CollectSides();
	void SetEndRooms();
	void GoRoundAtCorners();
	bool GoRoundAtCorner(int32 NodeIndex);
	bool GetIsBendBlocked(int32 NodeIndex) const;
	void GoRoundAlongSides();
	// Whether a side is free, or can bend round what is in its way; gives the curve it gets.
	bool FindWayAlongSide(const FSide& Side, FShieldRailCurve& OutCurve) const;
	void PushOutBlockedRuns();
	TArray<int32> GetStraightRun(int32 SideIndex) const;
	FVector2D GetOutward(int32 SideIndex) const;
	bool PushOut(const TArray<int32>& Run, const FVector2D& Offset);
	bool GetIsPushedRunFree(const TArray<int32>& Run, bool bMayBend) const;
	void FindFreeParts();
	void CheckCorners();
	void KeepWholeSides();
	void KeepAttachedParts();
	bool KeepAttachedPart(int32 SideIndex);
	void DropLooseParts();
	TArray<int32> GetSideGroups() const;
	bool GetCanGroupGo(const TArray<int32>& SideGroups, int32 GroupId) const;
	void AddSpurs();
	void TrimOpenCorners();
	void SetHeights();
	void LayKeptParts();
	TOptional<double> GetNetworkHeight(const FVector2D& Location) const;
};
