// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailPassing.h"

#include "ShieldRailJunctions.h"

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
	// Track of a branch may cross it this far from its switches, where it lies beside the line and not in a switch.
	constexpr double SwitchToCrossing = 1300.0;
	constexpr double CrossingToBufferStop = 700.0;
	// A switch of its own looks best this far from where the bends of a junction on the line begin.
	constexpr double SwitchToBend = 600.0;
	// What a waiting car needs; the same as in ShieldRailMeetings.
	constexpr double WaitingEndRoom = 620.0;
	constexpr double WaitingHalfCar = 500.0;
	constexpr double WaitingClearance = 580.0;

	bool GetIsLine(const FShieldRailNetwork& Network, const FShieldRailStretch& Stretch, const bool bOnlyLinks)
	{
		const FShieldRailTrack* Track = Network.FindTrack(Stretch.TrackId);
		if (Track == nullptr || Track->Source == EShieldRailTrackSource::Exit ||
			Track->Source == EShieldRailTrackSource::Spur || Track->Source == EShieldRailTrackSource::Passing ||
			Track->Source == EShieldRailTrackSource::Supply)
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

	/** @brief How a passing track meets the other track beside the line. */
	enum class ECrossing : uint8
	{
		None,
		// Goes straight over the branch of a junction.
		Plain,
		NotAllowed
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

		/** @return The lines within reach, the nearest first; near a junction there is more than one. */
		TArray<FLinePose> FindLines() const;
		/** Slides along the line; false when it fits nowhere, with the refusal that tells most. */
		bool TryLine(FShieldRailTrackPlan& OutPlan) const;
		bool GetIsStraight(const FTry& Try) const;
		TOptional<FShieldRailJoin> FindJoin(const FVector2D& Point) const;
		ECrossing FindCrossing(const FShieldRailCurve& Curve) const;
		/** @return Whether a car on the new track leaves room for one on the line, without standing on a crossing. */
		bool GetHasPlaceToWait(const FShieldRailTrackPlan& Plan) const;
		/** @return Whether no junction that was there has to give up one of its bends. */
		bool GetKeepsBends(const FShieldRailNetwork& Changed) const;
		/** @return Whether the switches stand clear of the bends of the junctions next to them. */
		bool GetHasFreeSwitches(const FShieldRailTrackPlan& Plan) const;
		FShieldRailTrackPlan PlanAt(const FTry& Try) const;
	};

	TArray<FLinePose> FPlanner::FindLines() const
	{
		TArray<TPair<double, FLinePose>> Found;
		for (const FShieldRailStretch& Stretch : M_Network.GetStretches())
		{
			double Gap = 0.0;
			const double Distance = Stretch.Curve.GetNearestDistance(M_Request.Point, Gap);
			if (Gap < M_Request.Reach && GetIsLine(M_Network, Stretch, M_Request.bOnlyLinks))
			{
				Found.Emplace(Gap, FLinePose{Stretch.Curve.GetPoint(Distance), Stretch.Curve.GetYawAt(Distance)});
			}
		}
		Found.StableSort([](const TPair<double, FLinePose>& Left, const TPair<double, FLinePose>& Right)
		{
			return Left.Key < Right.Key;
		});
		TArray<FLinePose> Lines;
		for (const TPair<double, FLinePose>& Candidate : Found)
		{
			// Two stretches of one straight line are the same line.
			const bool bIsKnown = Lines.ContainsByPredicate([&Candidate](const FLinePose& Known)
			{
				const FVector2D Between = Candidate.Value.Origin - Known.Origin;
				return FMath::Abs(FVector2D::CrossProduct(ShieldRailMath::GetDirection(Known.Yaw), Between)) < LineTolerance &&
					FMath::Abs(FMath::Sin(Candidate.Value.Yaw - Known.Yaw)) < FMath::Sin(FMath::DegreesToRadians(LineToleranceDegrees));
			});
			if (not bIsKnown)
			{
				Lines.Add(Candidate.Value);
			}
		}
		return Lines;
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

	ECrossing FPlanner::FindCrossing(const FShieldRailCurve& Curve) const
	{
		constexpr double JoinRoom = 50.0;
		const double Length = Curve.GetLength();
		const bool bIsBay = M_Request.Kind == EShieldRailPassingKind::Bay;
		const double Last = bIsBay ? Length - JoinRoom : Length;
		const double LastPlain = Length - (bIsBay ? SwitchToCrossing : CrossingToBufferStop);
		ECrossing Found = ECrossing::None;
		for (const FShieldRailStretch& Stretch : M_Network.GetStretches())
		{
			for (const FShieldRailCurveCrossing& Crossing : FShieldRailCurve::GetCrossings(Curve, Stretch.Curve))
			{
				if (Crossing.FirstDistance <= JoinRoom || Crossing.FirstDistance >= Last)
				{
					continue;
				}
				if (Crossing.FirstDistance < SwitchToCrossing || Crossing.FirstDistance > LastPlain ||
					not GetIsLine(M_Network, Stretch, false))
				{
					return ECrossing::NotAllowed;
				}
				Found = ECrossing::Plain;
			}
		}
		return Found;
	}

	bool FPlanner::GetHasPlaceToWait(const FShieldRailTrackPlan& Plan) const
	{
		constexpr double Step = 50.0;
		const FVector2D Forward = ShieldRailMath::GetDirection(M_Line.Yaw);
		for (const FShieldRailStretch& Stretch : Plan.Network.GetStretches())
		{
			const double Last = Stretch.Curve.GetLength() - WaitingEndRoom;
			for (double Along = WaitingEndRoom; Stretch.TrackId == Plan.TrackId && Along <= Last; Along += Step)
			{
				const auto GetIsClear = [this, &Stretch, &Forward](const double Distance)
				{
					const FVector2D FromLine = Stretch.Curve.GetPoint(Distance) - M_Line.Origin;
					return FMath::Abs(FVector2D::CrossProduct(Forward, FromLine)) >= WaitingClearance;
				};
				if (GetIsClear(Along - WaitingHalfCar) && GetIsClear(Along) && GetIsClear(Along + WaitingHalfCar))
				{
					return true;
				}
			}
		}
		return false;
	}

	bool FPlanner::GetKeepsBends(const FShieldRailNetwork& Changed) const
	{
		const FShieldRailJunctionSolver Before(M_Network);
		const FShieldRailJunctionSolver After(Changed);
		for (const FShieldRailNode& Node : M_Network.GetNodes())
		{
			const FShieldRailJunction* Old = Before.FindJunction(Node.Id);
			const FShieldRailJunction* New = Old == nullptr ? nullptr : After.FindJunction(Node.Id);
			if (Old != nullptr && (New == nullptr || New->Routes.Num() < Old->Routes.Num()))
			{
				return false;
			}
		}
		return true;
	}

	bool FPlanner::GetHasFreeSwitches(const FShieldRailTrackPlan& Plan) const
	{
		const FShieldRailJunctionSolver Solver(Plan.Network);
		for (const FShieldRailNode& Node : Plan.Network.GetNodes())
		{
			const FShieldRailJunction* Switch = M_Network.FindNode(Node.Id) == nullptr ? Solver.FindJunction(Node.Id) : nullptr;
			if (Switch == nullptr || Solver.GetIsPlainCrossing(Node.Id))
			{
				continue;
			}
			for (const FShieldRailArm& Arm : Switch->GetArms())
			{
				const FShieldRailJunction* Far = Arm.FarNodeId == INDEX_NONE ? nullptr : Solver.FindJunction(Arm.FarNodeId);
				const int32 FarArm = Far == nullptr ? INDEX_NONE : Far->FindArm(Arm.FarEnd);
				if (FarArm != INDEX_NONE && not Plan.Network.GetIsPassing(Arm.End.StretchId) &&
					Arm.Length - Far->LargestTrims[FarArm] < SwitchToBend)
				{
					return false;
				}
			}
		}
		return true;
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
		const ECrossing Crossing = FindCrossing(Plan.Curve);
		if (not Plan.Failures.IsEmpty() || Crossing == ECrossing::NotAllowed)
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
		if (Plan.GetIsAllowed() && Crossing == ECrossing::Plain &&
			(not GetHasPlaceToWait(Plan) || not GetKeepsBends(Plan.Network)))
		{
			Plan.Refusal = EShieldRailRefusal::NoRoomForJunction;
		}
		return Plan;
	}

	bool FPlanner::TryLine(FShieldRailTrackPlan& OutPlan) const
	{
		FShieldRailTrackPlan& First = OutPlan;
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
			// Fits, but with its switches among the bends of a junction; only taken when nothing on this side is better.
			TOptional<FShieldRailTrackPlan> Crowded;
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
					if (FindCrossing(Plan.Curve) == ECrossing::None || GetHasFreeSwitches(Plan))
					{
						OutPlan = Plan;
						return true;
					}
					Crowded = Crowded.IsSet() ? Crowded : Plan;
					continue;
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
			if (Crowded.IsSet())
			{
				OutPlan = Crowded.GetValue();
				return true;
			}
		}
		return false;
	}

	FShieldRailTrackPlan FPlanner::Run()
	{
		FShieldRailTrackPlan First;
		First.Refusal = EShieldRailRefusal::NotConnected;
		bool bHasFirst = false;
		for (const FLinePose& Line : FindLines())
		{
			M_Line = Line;
			FShieldRailTrackPlan Plan;
			if (TryLine(Plan))
			{
				return Plan;
			}
			// What is wrong with the nearest line is what the player wants to know.
			First = bHasFirst ? First : Plan;
			bHasFirst = true;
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
