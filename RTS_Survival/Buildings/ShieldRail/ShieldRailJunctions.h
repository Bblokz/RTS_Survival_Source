// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "ShieldRailNetwork.h"

/** @brief The part of an arm that one stretch makes up. */
struct FShieldRailArmSpan
{
	int32 StretchId = INDEX_NONE;
	// Whether the stretch runs away from the junction.
	bool bRunsOutward = true;
	// Where the stretch begins, along the arm.
	double ArmStart = 0.0;
	double Length = 0.0;
};

/** @brief Track leaving a junction, seen outward; it goes on through joints up to the next junction or dead end. */
struct FShieldRailArm
{
	FShieldRailStretchEnd End;
	FShieldRailCurve Curve;
	double Length = 0.0;
	TArray<FShieldRailArmSpan> Spans;
	// Where the arm ends; none when that is too far away to matter.
	int32 FarNodeId = INDEX_NONE;
	FShieldRailStretchEnd FarEnd;
};

/** @brief A way through a junction: straight on, or over a bend that leaves both arms at the same distance. */
struct FShieldRailRoute
{
	int32 FirstArm = INDEX_NONE;
	int32 SecondArm = INDEX_NONE;
	double TurnDegrees = 0.0;
	// Distance from the node at which the bend leaves the arms; zero for straight on.
	double Trim = 0.0;
	// The bend, from the first arm to the second; empty for straight on.
	FShieldRailCurve Curve;
	bool bIsTooTight = false;

	bool GetIsStraightOn() const { return Curve.Segments.IsEmpty(); }
	bool GetUsesArm(const int32 ArmIndex) const { return FirstArm == ArmIndex || SecondArm == ArmIndex; }
};

/** @brief A junction or a corner, worked out: its arms and the routes that fit between them. */
struct FShieldRailJunction
{
	int32 NodeId = INDEX_NONE;
	TSharedPtr<const TArray<FShieldRailArm>> SharedArms;
	TArray<FShieldRailRoute> Routes;
	// Whether every arm can be reached from every other.
	bool bIsConnected = false;
	// Whether a bend that cannot be left out is tighter than allowed.
	bool bIsTooTight = false;
	// Per arm: where its first and its last bend leave it, and where it is clear of the other arms.
	TArray<double> SmallestTrims;
	TArray<double> LargestTrims;
	TArray<double> Separations;

	const TArray<FShieldRailArm>& GetArms() const { return *SharedArms; }
	int32 FindArm(const FShieldRailStretchEnd& End) const;
};

/** @brief A spot where a new track can end on the network. */
struct FShieldRailJoinSpot
{
	FShieldRailJoin Join;
	FVector2D Location = FVector2D::ZeroVector;
	// For an open end the yaw in which track goes on from it; for a track the yaw of that track.
	double Yaw = 0.0;
};

/**
 * @brief Works out junctions on demand and keeps them. The network checks new track with it and the layout draws with it,
 * so that what is accepted is also what is shown. Make a new one after every change of the network.
 */
class FShieldRailJunctionSolver
{
public:
	explicit FShieldRailJunctionSolver(const FShieldRailNetwork& Network);
	FShieldRailJunctionSolver(const FShieldRailJunctionSolver&) = delete;
	FShieldRailJunctionSolver& operator=(const FShieldRailJunctionSolver&) = delete;

	/** @return The junction or corner at a node; null for a dead end or where track runs on smoothly. */
	const FShieldRailJunction* FindJunction(int32 NodeId) const;
	const TArray<FShieldRailStretchEnd>& GetEnds(int32 NodeId) const;
	/** @return Per arm how far the junction decides where sleepers go; never overlaps the junction at the far end. */
	TArray<double> GetSleeperZones(const FShieldRailJunction& Junction) const;

	/**
	 * @brief Where on a stretch another track can join without getting in the way of the junctions at its ends.
	 * @param StretchId The stretch to join.
	 * @param RoomTowardsStart Length the new junction needs on the side of the stretch's start.
	 * @param RoomTowardsEnd The same on the other side.
	 * @param OutRange From and to, along the stretch.
	 * @return Whether there is any room.
	 */
	bool GetJoinRange(int32 StretchId, double RoomTowardsStart, double RoomTowardsEnd, FVector2D& OutRange) const;

	/**
	 * @brief Finds the open end or the spot on a track nearest to a point; slides along the track to where it has room.
	 * @param Point Where the player points.
	 * @param SnapDistance How far the spot may be from it.
	 * @param JoinDegrees The angle at which the new track arrives; a wider one needs more room.
	 * @param OutSpot The spot, when there is one.
	 * @return None; no room when there is track near but no spot; invalid when there is no track near.
	 */
	EShieldRailRefusal FindJoinSpot(
		const FVector2D& Point, double SnapDistance, double JoinDegrees, FShieldRailJoinSpot& OutSpot) const;

private:
	using FJunctionMap = TMap<int32, TUniquePtr<FShieldRailJunction>>;

	const FShieldRailNetwork& M_Network;
	TMap<int32, TArray<FShieldRailStretchEnd>> M_EndsByNode;
	// Every bend that fits its own two arms.
	mutable FJunctionMap M_WithAllBends;
	// Without the bends that leave no room for what the far end cannot do without.
	mutable FJunctionMap M_WithLikelyBends;
	mutable FJunctionMap M_Solved;

	bool GetIsJoint(int32 NodeId) const;
	FShieldRailArm MakeArm(int32 NodeId, const FShieldRailStretchEnd& End) const;
	const FShieldRailJunction* FindWithAllBends(int32 NodeId) const;
	const FShieldRailJunction* FindWithLikelyBends(int32 NodeId) const;
	TUniquePtr<FShieldRailJunction> Solve(int32 NodeId, const FShieldRailJunction& Likely) const;
	double GetRoomForArm(int32 NodeId, int32 ArmIndex, const FShieldRailJunction& Likely) const;
	double GetRoomTakenAtEnd(const FShieldRailStretchEnd& End, int32 NodeId) const;
	bool FindOpenEnd(const FVector2D& Point, double SnapDistance, FShieldRailJoinSpot& OutSpot) const;
};
