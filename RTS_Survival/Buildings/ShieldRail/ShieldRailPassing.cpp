// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailPassing.h"

namespace ShieldRailPassingPrivate
{
	// Between the middles of both tracks; a car is 532 wide.
	constexpr double Spacing = 650.0;
	// Along the line, from the switch to where the track has reached that distance: 40 degrees.
	constexpr double LeadLength = 775.0;
	// From switch to switch of a bay. With its switches it fits on the 49 metre side of a loop round one plate.
	constexpr double BayLength = 3900.0;
	// From the switch of a siding to its buffer stop.
	constexpr double SidingLength = 2350.0;
	// The bend through a switch leaves the line this far before it.
	constexpr double SwitchRoom = 440.0;
	constexpr double ShiftStep = 100.0;
	constexpr double LargestShift = 2000.0;
	constexpr double LineTolerance = 5.0;
	constexpr double LineToleranceDegrees = 1.0;

	bool GetIsLine(const FShieldRailNetwork& Network, const FShieldRailStretch& Stretch, const bool bOnlyLinks)
	{
		const FShieldRailTrack* Track = Network.FindTrack(Stretch.TrackId);
		if (Track == nullptr || Track->Source == EShieldRailTrackSource::Exit ||
			Track->Source == EShieldRailTrackSource::Spur || Track->Source == EShieldRailTrackSource::Passing)
		{
			return false;
		}
		return not bOnlyLinks || Track->Source == EShieldRailTrackSource::Link;
	}

	/** @brief The line at the point: one spot on it and its direction. */
	struct FLinePose
	{
		FVector2D Origin = FVector2D::ZeroVector;
		double Yaw = 0.0;

		FVector2D GetPoint(const double Along, const double Aside) const
		{
			const FVector2D Forward = ShieldRailMath::GetDirection(Yaw);
			return Origin + Forward * Along + FVector2D(-Forward.Y, Forward.X) * Aside;
		}
	};

	/** @brief One place to try. */
	struct FTry
	{
		// Of the first switch, from the origin along the line.
		double Start = 0.0;
		// To which side along the line it runs from there.
		double Forward = 1.0;
		double Side = 1.0;
	};

	class FPlanner
	{
	public:
		FPlanner(
			const FShieldRailNetwork& Network, const FShieldRailPassingRequest& Request, const FShieldRailTerrain& Terrain)
			: M_Network(Network)
			, M_Request(Request)
			, M_Terrain(Terrain)
		{
		}

		FShieldRailTrackPlan Run();

	private:
		const FShieldRailNetwork& M_Network;
		const FShieldRailPassingRequest& M_Request;
		const FShieldRailTerrain& M_Terrain;
		FLinePose M_Line;

		bool FindLine();
		bool GetIsStraight(const FTry& Try) const;
		TOptional<FShieldRailJoin> FindJoin(const FVector2D& Point) const;
		bool GetDoesCrossTrack(const FShieldRailCurve& Curve) const;
		FShieldRailTrackPlan PlanAt(const FTry& Try) const;
	};

	bool FPlanner::FindLine()
	{
		double SmallestGap = M_Request.Reach;
		bool bHasLine = false;
		for (const FShieldRailStretch& Stretch : M_Network.GetStretches())
		{
			double Gap = 0.0;
			const double Distance = Stretch.Curve.GetNearestDistance(M_Request.Point, Gap);
			if (Gap < SmallestGap && GetIsLine(M_Network, Stretch, M_Request.bOnlyLinks))
			{
				SmallestGap = Gap;
				M_Line = {Stretch.Curve.GetPoint(Distance), Stretch.Curve.GetYawAt(Distance)};
				bHasLine = true;
			}
		}
		return bHasLine;
	}

	/** @return The join on the line at a point that has to lie on it and run along it; unset where it does not. */
	TOptional<FShieldRailJoin> FPlanner::FindJoin(const FVector2D& Point) const
	{
		for (const FShieldRailStretch& Stretch : M_Network.GetStretches())
		{
			double Gap = 0.0;
			const double Distance = Stretch.Curve.GetNearestDistance(Point, Gap);
			// Both directions along the line count as the same.
			const double Turn = FMath::Abs(FMath::Sin(Stretch.Curve.GetYawAt(Distance) - M_Line.Yaw));
			if (Gap < LineTolerance && Turn < FMath::Sin(FMath::DegreesToRadians(LineToleranceDegrees)) &&
				GetIsLine(M_Network, Stretch, M_Request.bOnlyLinks))
			{
				return FShieldRailJoin::MakeTrack(Stretch.TrackId, Stretch.TrackStart + Distance);
			}
		}
		return {};
	}

	bool FPlanner::GetIsStraight(const FTry& Try) const
	{
		constexpr double Step = 200.0;
		const double Length = ShieldRailPassing::GetLineLength(M_Request.Kind);
		const int32 StepCount = FMath::CeilToInt32(Length / Step);
		for (int32 StepIndex = 0; StepIndex <= StepCount; ++StepIndex)
		{
			const double Along = Length * StepIndex / StepCount - SwitchRoom;
			if (not FindJoin(M_Line.GetPoint(Try.Start + Try.Forward * Along, 0.0)).IsSet())
			{
				return false;
			}
		}
		return true;
	}

	bool FPlanner::GetDoesCrossTrack(const FShieldRailCurve& Curve) const
	{
		constexpr double JoinRoom = 50.0;
		const double Length = Curve.GetLength();
		const double Last = M_Request.Kind == EShieldRailPassingKind::Bay ? Length - JoinRoom : Length;
		return M_Network.GetStretches().ContainsByPredicate([&Curve, JoinRoom, Last](const FShieldRailStretch& Stretch)
		{
			return FShieldRailCurve::GetCrossings(Curve, Stretch.Curve).ContainsByPredicate(
				[JoinRoom, Last](const FShieldRailCurveCrossing& Crossing)
				{
					return Crossing.FirstDistance > JoinRoom && Crossing.FirstDistance < Last;
				});
		});
	}

	FShieldRailTrackPlan FPlanner::PlanAt(const FTry& Try) const
	{
		FShieldRailTrackPlan Plan;
		const bool bIsBay = M_Request.Kind == EShieldRailPassingKind::Bay;
		const auto GetPoint = [this, &Try](const double Along, const double Aside)
		{
			return M_Line.GetPoint(Try.Start + Try.Forward * Along, Aside * Try.Side);
		};
		TArray<FVector2D> Points = {GetPoint(0.0, 0.0), GetPoint(LeadLength, Spacing)};
		Points.Add(bIsBay ? GetPoint(BayLength - LeadLength, Spacing) : GetPoint(SidingLength, Spacing));
		if (bIsBay)
		{
			Points.Add(GetPoint(BayLength, 0.0));
		}
		FShieldRailSmoothing Smoothing;
		Smoothing.PreferredRadius = ShieldRailKit::SmallestRadius;
		Smoothing.LineTolerance = 0.0;
		ShieldRailPaths::MakeSmoothCurve(Points, Smoothing, Plan.Curve, Plan.Failures);
		const TOptional<FShieldRailJoin> StartJoin = FindJoin(Points[0]);
		const TOptional<FShieldRailJoin> EndJoin = bIsBay ? FindJoin(Points.Last()) : FShieldRailJoin();
		if (not GetIsStraight(Try) || not StartJoin.IsSet() || not EndJoin.IsSet())
		{
			Plan.Refusal = EShieldRailRefusal::NoStraightTrack;
			return Plan;
		}
		Plan.StartJoin = StartJoin.GetValue();
		Plan.EndJoin = EndJoin.GetValue();
		ShieldRailPaths::FindBlockedParts(
			Plan.Curve, M_Terrain.BlockedAreas, ShieldRailKit::BedHalfWidthAtGround, Plan.Failures);
		const TOptional<double> EndHeight =
			bIsBay ? TOptional<double>(M_Network.GetJoinHeight(Plan.EndJoin, 0.0)) : TOptional<double>();
		ShieldRailPaths::SetHeights(
			M_Terrain, M_Network.GetJoinHeight(Plan.StartJoin, 0.0), EndHeight, Plan.Curve, Plan.Failures);
		if (not Plan.Failures.IsEmpty() || GetDoesCrossTrack(Plan.Curve))
		{
			Plan.Refusal = Plan.Failures.IsEmpty() ? EShieldRailRefusal::TooCloseToTrack : Plan.Failures[0].Reason;
			return Plan;
		}
		FShieldRailNewTrack NewTrack;
		NewTrack.Source = EShieldRailTrackSource::Passing;
		NewTrack.StartJoin = Plan.StartJoin;
		NewTrack.EndJoin = Plan.EndJoin;
		Plan.Network = M_Network;
		Plan.Refusal = Plan.Network.AddTrack(Plan.Curve, NewTrack, Plan.TrackId);
		if (Plan.GetIsAllowed() &&
			not ShieldRailPaths::GetDoJunctionBendsFit(Plan.Network, Plan.TrackId, M_Terrain.BlockedAreas))
		{
			Plan.Refusal = EShieldRailRefusal::Blocked;
		}
		return Plan;
	}

	FShieldRailTrackPlan FPlanner::Run()
	{
		FShieldRailTrackPlan First;
		First.Refusal = EShieldRailRefusal::NotConnected;
		if (not FindLine())
		{
			return First;
		}
		const FVector2D Forward = ShieldRailMath::GetDirection(M_Line.Yaw);
		const FVector2D ToPoint = M_Request.Point - M_Line.Origin;
		const double MouseSide = FVector2D::DotProduct(ToPoint, FVector2D(-Forward.Y, Forward.X)) < 0.0 ? -1.0 : 1.0;
		const bool bIsBay = M_Request.Kind == EShieldRailPassingKind::Bay;
		const double Direction = not bIsBay && M_Request.bIsFlipped ? -1.0 : 1.0;
		const double Middle = (bIsBay ? BayLength : SidingLength) * 0.5;
		const int32 LargestStep = FMath::RoundToInt32(LargestShift / ShiftStep);
		bool bHasFirst = false;
		for (const double Side : {MouseSide, -MouseSide})
		{
			for (int32 Index = 0; Index <= 2 * LargestStep; ++Index)
			{
				// Nearest to the mouse first: 0, 1, -1, 2, -2.
				const double Shift = ShiftStep * ((Index + 1) / 2) * (Index % 2 == 1 ? 1.0 : -1.0);
				const FTry Try = {Shift - Direction * Middle, Direction, Side};
				if (bHasFirst && not GetIsStraight(Try))
				{
					continue;
				}
				const FShieldRailTrackPlan Plan = PlanAt(Try);
				if (Plan.GetIsAllowed())
				{
					return Plan;
				}
				// What is wrong where there is a straight line tells more than that there is none.
				const bool bTellsMore = bHasFirst && First.Refusal == EShieldRailRefusal::NoStraightTrack &&
					Plan.Refusal != EShieldRailRefusal::NoStraightTrack;
				if (not bHasFirst || bTellsMore)
				{
					First = Plan;
					bHasFirst = true;
				}
			}
		}
		return First;
	}
}

double ShieldRailPassing::GetLineLength(const EShieldRailPassingKind Kind)
{
	using namespace ShieldRailPassingPrivate;
	return Kind == EShieldRailPassingKind::Bay ? BayLength + 2.0 * SwitchRoom : SidingLength + SwitchRoom;
}

double ShieldRailPassing::GetTrackLength(const EShieldRailPassingKind Kind)
{
	using namespace ShieldRailPassingPrivate;
	const double Lead = FMath::Sqrt(FMath::Square(LeadLength) + FMath::Square(Spacing));
	return Kind == EShieldRailPassingKind::Bay
		       ? BayLength + 2.0 * (Lead - LeadLength)
		       : SidingLength + Lead - LeadLength;
}

FShieldRailTrackPlan ShieldRailPassing::Plan(
	const FShieldRailNetwork& Network, const FShieldRailPassingRequest& Request, const FShieldRailTerrain& Terrain)
{
	return ShieldRailPassingPrivate::FPlanner(Network, Request, Terrain).Run();
}
