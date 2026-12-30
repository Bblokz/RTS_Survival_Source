// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailBranch.h"

#include "ShieldRailJunctions.h"
#include "ShieldRailNetwork.h"
#include "ShieldRailPaths.h"
#include "SupplyLine/ShieldRailSupplyRoute.h"

namespace ShieldRailBranchPrivate
{
	constexpr double LargestSkewDegrees = 10.0;

	FVector2D GetPoint(const FShieldRailBranch& Branch, const double Distance)
	{
		return Branch.InnerEnd + FVector2D(Distance, 0.0).GetRotated(Branch.YawDegrees);
	}

	/** @brief Where the line of the branch meets the loop. */
	struct FMeeting
	{
		FShieldRailJoin Join;
		// From the edge of the platform.
		double Distance = UE_DOUBLE_BIG_NUMBER;
	};

	FMeeting FindLoop(const FShieldRailBranch& Branch, const FShieldRailNetwork& Network)
	{
		const FShieldRailCurve Line = FShieldRailCurve::MakeStraight(
			GetPoint(Branch, Branch.LengthOnPlatform), GetPoint(Branch, Branch.LengthOnPlatform + Branch.LargestReach));
		const double LineYaw = Line.GetYawAt(0.0);
		FMeeting Nearest;
		for (const FShieldRailStretch& Stretch : Network.GetStretches())
		{
			const FShieldRailTrack* Track = Network.FindTrack(Stretch.TrackId);
			if (Track == nullptr || Track->Source != EShieldRailTrackSource::Loop)
			{
				continue;
			}
			for (const FShieldRailCurveCrossing& Crossing : FShieldRailCurve::GetCrossings(Line, Stretch.Curve))
			{
				const double Along = FMath::Abs(FMath::Cos(Stretch.Curve.GetYawAt(Crossing.SecondDistance) - LineYaw));
				if (Crossing.FirstDistance < Nearest.Distance &&
					Along < FMath::Sin(FMath::DegreesToRadians(LargestSkewDegrees)))
				{
					Nearest.Distance = Crossing.FirstDistance;
					Nearest.Join = FShieldRailJoin::MakeTrack(Track->Id, Stretch.TrackStart + Crossing.SecondDistance);
				}
			}
		}
		return Nearest;
	}

	/** The track lies on the platform up to its edge and goes down to the loop after that. @return False when too steep. */
	bool SetHeights(const FShieldRailTerrain& Terrain, const double EdgeDistance, const double EndHeight,
	                FShieldRailCurve& InOutCurve)
	{
		const double Length = InOutCurve.GetLength();
		const double Floor = Terrain.GetGroundHeight(InOutCurve.GetPoint(0.0));
		InOutCurve.Knots = {
			{0.0, Floor, Floor},
			{EdgeDistance, Floor, Floor},
			{Length, EndHeight, Terrain.GetGroundHeight(InOutCurve.GetPoint(Length))}
		};
		const double Slope = FMath::RadiansToDegrees(FMath::Atan2(FMath::Abs(EndHeight - Floor), Length - EdgeDistance));
		return Slope <= ShieldRailKit::SteepestDegrees;
	}

	bool GetIsJunctionGood(const FShieldRailNetwork& Network, const FShieldRailTrack& Track)
	{
		constexpr double Tiny = 1.0;
		const FShieldRailStretch* Last = Network.FindStretchOnTrack(Track.Id, Track.Length - Tiny);
		const FShieldRailJunctionSolver Solver(Network);
		const FShieldRailJunction* Junction = Last == nullptr ? nullptr : Solver.FindJunction(Last->EndNodeId);
		return Junction != nullptr && not Junction->bIsTooTight && Junction->bIsConnected;
	}

}

bool ShieldRailBranches::GetIsStillJoined(const FShieldRailNetwork& Network, const FShieldRailTrack& Track)
{
	constexpr double Tiny = 1.0;
	constexpr int32 EndsOfJunction = 3;
	const FShieldRailStretch* Last = Network.FindStretchOnTrack(Track.Id, Track.Length - Tiny);
	return Last != nullptr && Network.GetEndsAtNode(Last->EndNodeId).Num() >= EndsOfJunction;
}

EShieldRailRefusal ShieldRailBranches::Lay(
	const FShieldRailBranch& Branch, const FShieldRailTerrain& Terrain, FShieldRailNetwork& InOutNetwork)
{
	using namespace ShieldRailBranchPrivate;
	const FMeeting Meeting = FindLoop(Branch, InOutNetwork);
	if (not Meeting.Join.GetIsJoined())
	{
		return EShieldRailRefusal::NotConnected;
	}
	FShieldRailCurve Curve = FShieldRailCurve::MakeStraight(
		Branch.InnerEnd, GetPoint(Branch, Branch.LengthOnPlatform + Meeting.Distance));
	if (not SetHeights(Terrain, Branch.LengthOnPlatform, InOutNetwork.GetJoinHeight(Meeting.Join, 0.0), Curve))
	{
		return EShieldRailRefusal::TooSteep;
	}
	FShieldRailNewTrack NewTrack;
	NewTrack.Source = Branch.Source;
	NewTrack.EndJoin = Meeting.Join;
	// A supply line that ends there stays when the loop and this branch are laid anew.
	NewTrack.StartJoin = ShieldRailSupplyRoute::FindOpenEnd(InOutNetwork, Branch.InnerEnd);
	FShieldRailNetwork Changed = InOutNetwork;
	int32 TrackId = INDEX_NONE;
	const EShieldRailRefusal Refusal = Changed.AddTrack(Curve, NewTrack, TrackId);
	if (Refusal != EShieldRailRefusal::None)
	{
		return Refusal;
	}
	if (not GetIsJunctionGood(Changed, *Changed.FindTrack(TrackId)))
	{
		return EShieldRailRefusal::NoRoomForJunction;
	}
	if (not ShieldRailPaths::GetDoJunctionBendsFit(Changed, TrackId, Terrain.BlockedAreas))
	{
		return EShieldRailRefusal::Blocked;
	}
	Changed.SetTrackRanges(
		TrackId, {FShieldRailTrackRange{EShieldRailRangeKind::Slab, 0.0, Branch.SlabLength}});
	InOutNetwork = MoveTemp(Changed);
	return EShieldRailRefusal::None;
}
