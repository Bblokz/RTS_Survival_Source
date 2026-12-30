// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailJunctionLayout.h"

#include "ShieldRailLayoutParts.h"

namespace ShieldRailJunctionLayoutPrivate
{
	// Bends lie over the gravel of the arms.
	constexpr double BendHeightOffset = 1.6;
	constexpr double BendHeightStep = 0.4;
	constexpr double SmallestLine = 1.0;
	// Sleepers may overlap by this much before one of them goes.
	constexpr double WidthSlack = 14.0;
	constexpr double LengthSlack = 60.0;
	// A long sleeper carries another line up to this far aside, and this much askew.
	constexpr double LargestCarryOffset = 480.0;
	constexpr double LargestCarrySine = 0.574;
	constexpr double SmallestCarryOffset = 5.0;
	constexpr double LongestSleeper = 860.0;
	// Rails that cross at a sharper angle run together too long for a frog.
	constexpr double SmallestFrogDegrees = 12.0;
	constexpr double SmallestFrogSpacing = 45.0;
	constexpr double LargestGuardedDegrees = 60.0;
	// The guard rail's mesh stands this far beside the middle of the running rail.
	constexpr double GuardToRail = 31.0;
	constexpr double SmallestGuardToFrog = 90.0;
	// Clear of the gravel and of a rail car that is 8.5 metres wide.
	constexpr double SignalOffset = 470.0;
	// The points move just beside the place where a bend's own rails begin.
	constexpr double BendStartToPoints = 150.0;

	/** @return The frog whose casting covers the rails at this acute angle. */
	EShieldRailPieceType GetFrogType(const double Degrees)
	{
		if (Degrees >= 60.0)
		{
			return EShieldRailPieceType::Frog;
		}
		if (Degrees >= 35.0)
		{
			return EShieldRailPieceType::Frog_45;
		}
		return Degrees >= 22.0 ? EShieldRailPieceType::Frog_30 : EShieldRailPieceType::Frog_20;
	}

	/** @return The turn from one rail to another, both seen as lines without a direction: at most a quarter turn. */
	double GetAcuteTurn(const double FromYaw, const double ToYaw)
	{
		const double Turn = ShieldRailMath::WrapAngle(ToYaw - FromYaw);
		if (Turn > UE_DOUBLE_HALF_PI)
		{
			return Turn - UE_DOUBLE_PI;
		}
		return Turn < -UE_DOUBLE_HALF_PI ? Turn + UE_DOUBLE_PI : Turn;
	}

	EShieldRailPieceType GetLongSleeper(const double Length)
	{
		if (Length <= 561.0)
		{
			return EShieldRailPieceType::Sleeper_560;
		}
		if (Length <= 661.0)
		{
			return EShieldRailPieceType::Sleeper_660;
		}
		return Length <= 761.0 ? EShieldRailPieceType::Sleeper_760 : EShieldRailPieceType::Sleeper_860;
	}

	double GetLongSleeperLength(const EShieldRailPieceType Type)
	{
		switch (Type)
		{
		case EShieldRailPieceType::Sleeper_560:
			return 560.0;
		case EShieldRailPieceType::Sleeper_660:
			return 660.0;
		case EShieldRailPieceType::Sleeper_760:
			return 760.0;
		default:
			return LongestSleeper;
		}
	}

	EShieldRailLook GetSharedLook(const EShieldRailLook First, const EShieldRailLook Second)
	{
		const bool bIsPlanned = First == EShieldRailLook::Planned || Second == EShieldRailLook::Planned;
		return bIsPlanned ? EShieldRailLook::Planned : EShieldRailLook::Built;
	}
}

FShieldRailJunctionLayout::FShieldRailJunctionLayout(
	const FShieldRailNetwork& Network, const FShieldRailJunction& Junction, const TArray<double>& SleeperZones,
	const TArray<FShieldRailCrossingOver>& Crossings)
	: M_Network(Network)
	, M_Junction(Junction)
	, M_Arms(Junction.GetArms())
	, M_SleeperZones(SleeperZones)
	, M_SmallestTrims(Junction.SmallestTrims)
{
	for (const FShieldRailCrossingOver& Crossing : Crossings)
	{
		for (int32 PassingIndex = 0; PassingIndex < Crossing.PassingArms.Num(); ++PassingIndex)
		{
			M_Arms.Add(Crossing.PassingArms[PassingIndex]);
			M_SleeperZones.Add(Crossing.Reaches[PassingIndex]);
			M_SmallestTrims.Add(0.0);
		}
	}
	MakeLines();
}

bool FShieldRailJunctionLayout::FFootprint::GetDoesOverlap(const FFootprint& Other) const
{
	const FVector2D Between = Other.Centre - Centre;
	const FVector2D Aside(-Along.Y, Along.X);
	const FVector2D OtherAside(-Other.Along.Y, Other.Along.X);
	for (const FVector2D& Axis : {Along, Aside, Other.Along, OtherAside})
	{
		const double Reach = HalfWidth * FMath::Abs(FVector2D::DotProduct(Along, Axis)) +
			HalfLength * FMath::Abs(FVector2D::DotProduct(Aside, Axis)) +
			Other.HalfWidth * FMath::Abs(FVector2D::DotProduct(Other.Along, Axis)) +
			Other.HalfLength * FMath::Abs(FVector2D::DotProduct(OtherAside, Axis));
		if (FMath::Abs(FVector2D::DotProduct(Between, Axis)) >= Reach)
		{
			return false;
		}
	}
	return true;
}

TArray<int32> FShieldRailJunctionLayout::GetSortedRoutes() const
{
	TArray<int32> RouteIndices;
	for (int32 RouteIndex = 0; RouteIndex < M_Junction.Routes.Num(); ++RouteIndex)
	{
		RouteIndices.Add(RouteIndex);
	}
	const FShieldRailJunction& Junction = M_Junction;
	const auto GetNewestStretch = [&Junction](const FShieldRailRoute& Route)
	{
		return FMath::Max(
			Junction.GetArms()[Route.FirstArm].End.StretchId, Junction.GetArms()[Route.SecondArm].End.StretchId);
	};
	RouteIndices.StableSort([&Junction, &GetNewestStretch](const int32 Left, const int32 Right)
	{
		const FShieldRailRoute& LeftRoute = Junction.Routes[Left];
		const FShieldRailRoute& RightRoute = Junction.Routes[Right];
		// In hundredths, so that noise in the angle does not decide.
		const int32 LeftTurn = FMath::RoundToInt32(LeftRoute.TurnDegrees * 100.0);
		const int32 RightTurn = FMath::RoundToInt32(RightRoute.TurnDegrees * 100.0);
		if (LeftTurn != RightTurn)
		{
			return LeftTurn < RightTurn;
		}
		return GetNewestStretch(LeftRoute) < GetNewestStretch(RightRoute);
	});
	return RouteIndices;
}

void FShieldRailJunctionLayout::MakeLines()
{
	const TArray<FShieldRailArm>& Arms = M_Arms;
	const TArray<int32> SortedRoutes = GetSortedRoutes();
	TArray<int32> ArmOrder;
	for (const int32 RouteIndex : SortedRoutes)
	{
		const FShieldRailRoute& Route = M_Junction.Routes[RouteIndex];
		if (Route.GetIsStraightOn())
		{
			ArmOrder.AddUnique(Route.FirstArm);
			ArmOrder.AddUnique(Route.SecondArm);
		}
	}
	for (int32 OrderIndex = 0; OrderIndex < FMath::Min(2, ArmOrder.Num()); ++OrderIndex)
	{
		M_MainArms.Add(ArmOrder[OrderIndex]);
	}
	for (int32 ArmIndex = 0; ArmIndex < Arms.Num(); ++ArmIndex)
	{
		ArmOrder.AddUnique(ArmIndex);
	}
	for (const int32 ArmIndex : ArmOrder)
	{
		const double From = M_SmallestTrims[ArmIndex];
		if (M_SleeperZones[ArmIndex] - From <= ShieldRailJunctionLayoutPrivate::SmallestLine)
		{
			continue;
		}
		FLine Line;
		Line.Curve = Arms[ArmIndex].Curve.GetPart(From, M_SleeperZones[ArmIndex]);
		Line.ArmIndex = ArmIndex;
		Line.ArmStart = From;
		Line.Look = GetArmLook(ArmIndex);
		M_Lines.Add(MoveTemp(Line));
	}
	for (int32 BendIndex = 0; BendIndex < SortedRoutes.Num(); ++BendIndex)
	{
		const FShieldRailRoute& Route = M_Junction.Routes[SortedRoutes[BendIndex]];
		if (not Route.GetIsStraightOn())
		{
			AddBendLine(Route, BendIndex);
		}
	}
}

void FShieldRailJunctionLayout::AddBendLine(const FShieldRailRoute& Route, const int32 BendIndex)
{
	const TArray<FShieldRailArm>& Arms = M_Junction.GetArms();
	const FShieldRailCurve& First = Arms[Route.FirstArm].Curve;
	const FShieldRailCurve& Second = Arms[Route.SecondArm].Curve;
	FLine Line;
	Line.Curve = Route.Curve;
	Line.Curve.Knots.Reset();
	Line.Curve.Knots.Add({0.0, First.GetHeight(Route.Trim), First.GetGround(Route.Trim)});
	Line.Curve.Knots.Add({Route.Curve.GetLength(), Second.GetHeight(Route.Trim), Second.GetGround(Route.Trim)});
	Line.BendIndex = BendIndex;
	Line.Look = ShieldRailJunctionLayoutPrivate::GetSharedLook(GetArmLook(Route.FirstArm), GetArmLook(Route.SecondArm));
	const double JustBefore = FMath::Max(Route.Trim - 1.0, 0.0);
	if (GetIsCut(Route.FirstArm, JustBefore) || GetIsCut(Route.SecondArm, JustBefore))
	{
		Line.Look = EShieldRailLook::Cut;
	}
	M_Lines.Add(MoveTemp(Line));
}

const FShieldRailStretch* FShieldRailJunctionLayout::FindStretchUnder(
	const int32 ArmIndex, const double ArmDistance, double& OutDistance) const
{
	for (const FShieldRailArmSpan& Span : M_Arms[ArmIndex].Spans)
	{
		if (ArmDistance <= Span.ArmStart + Span.Length + 1.0e-6)
		{
			const double Along = FMath::Clamp(ArmDistance - Span.ArmStart, 0.0, Span.Length);
			OutDistance = Span.bRunsOutward ? Along : Span.Length - Along;
			return M_Network.FindStretch(Span.StretchId);
		}
	}
	return nullptr;
}

EShieldRailLook FShieldRailJunctionLayout::GetArmLook(const int32 ArmIndex) const
{
	const FShieldRailStretch* Stretch = M_Network.FindStretch(M_Arms[ArmIndex].End.StretchId);
	const FShieldRailTrack* Track = Stretch == nullptr ? nullptr : M_Network.FindTrack(Stretch->TrackId);
	return Track != nullptr && Track->bIsBuilt ? EShieldRailLook::Built : EShieldRailLook::Planned;
}

bool FShieldRailJunctionLayout::GetIsCut(const int32 ArmIndex, const double ArmDistance) const
{
	double Distance = 0.0;
	const FShieldRailStretch* Stretch = FindStretchUnder(ArmIndex, ArmDistance, Distance);
	return Stretch != nullptr && ShieldRailLayoutParts::GetIsInAny(M_Network.GetCutsOnStretch(*Stretch), Distance);
}

bool FShieldRailJunctionLayout::GetHasSleepers(const int32 ArmIndex, const double ArmDistance) const
{
	double Distance = 0.0;
	const FShieldRailStretch* Stretch = FindStretchUnder(ArmIndex, ArmDistance, Distance);
	const FShieldRailTrack* Track = Stretch == nullptr ? nullptr : M_Network.FindTrack(Stretch->TrackId);
	if (Track == nullptr)
	{
		return false;
	}
	const double TrackDistance = Stretch->TrackStart + Distance;
	return ShieldRailLayoutParts::GetHasRoomForSleeper(Track->Ranges, TrackDistance);
}

void FShieldRailJunctionLayout::AddPieces(TArray<FShieldRailPiece>& OutPieces)
{
	for (int32 LineIndex = 0; LineIndex < M_Lines.Num(); ++LineIndex)
	{
		if (M_Lines[LineIndex].BendIndex != INDEX_NONE)
		{
			AddBendBed(M_Lines[LineIndex], OutPieces);
			AddBendRail(LineIndex, -ShieldRailKit::HalfGauge, OutPieces);
			AddBendRail(LineIndex, ShieldRailKit::HalfGauge, OutPieces);
		}
		for (const FSleeper& Sleeper : GetSleepers(M_Lines[LineIndex]))
		{
			AddSleeperPiece(LineIndex, Sleeper, OutPieces);
		}
	}
	for (int32 FirstLine = 0; FirstLine < M_Lines.Num(); ++FirstLine)
	{
		for (int32 SecondLine = FirstLine + 1; SecondLine < M_Lines.Num(); ++SecondLine)
		{
			AddFrogs(FirstLine, SecondLine, OutPieces);
		}
	}
	AddGuardRails(OutPieces);
	for (int32 ArmIndex = 0; ArmIndex < M_Junction.GetArms().Num(); ++ArmIndex)
	{
		AddSwitchStand(ArmIndex, OutPieces);
		AddSignal(ArmIndex, OutPieces);
	}
}

void FShieldRailJunctionLayout::AddBendBed(const FLine& Line, TArray<FShieldRailPiece>& OutPieces) const
{
	using namespace ShieldRailJunctionLayoutPrivate;
	if (Line.Look == EShieldRailLook::Cut)
	{
		return;
	}
	const double HeightOffset = BendHeightOffset + BendHeightStep * Line.BendIndex;
	double SegmentStart = 0.0;
	for (const FShieldRailSegment& Segment : Line.Curve.Segments)
	{
		const int32 PieceCount = FMath::Max(1, FMath::RoundToInt32(Segment.Length / ShieldRailKit::PieceLength));
		const double PieceLength = Segment.Length / PieceCount;
		for (int32 PieceIndex = 0; PieceIndex < PieceCount; ++PieceIndex)
		{
			const double From = SegmentStart + PieceLength * PieceIndex;
			OutPieces.Add(ShieldRailLayoutParts::MakeBentPiece(
				EShieldRailPieceType::Bed_400, Line.Look, Line.Curve, From, From + PieceLength, HeightOffset));
		}
		SegmentStart += Segment.Length;
	}
}

double FShieldRailJunctionLayout::GetSharedRailLength(
	const int32 LineIndex, const double RailOffset, const bool bFromStart) const
{
	using namespace ShieldRailJunctionLayoutPrivate;
	constexpr double Step = 10.0;
	const FShieldRailCurve& Curve = M_Lines[LineIndex].Curve;
	const double Length = Curve.GetLength();
	TArray<FShieldRailCurve> OtherRails;
	for (int32 OtherLine = 0; OtherLine < LineIndex; ++OtherLine)
	{
		OtherRails.Add(M_Lines[OtherLine].Curve.GetOffsetToRight(-ShieldRailKit::HalfGauge));
		OtherRails.Add(M_Lines[OtherLine].Curve.GetOffsetToRight(ShieldRailKit::HalfGauge));
	}
	// Whether a rail that is there already touches this one here, side by side and not just end to end.
	const auto GetIsShared = [&](const double FromEnd, const double LargestSine)
	{
		const double Distance = bFromStart ? FromEnd : Length - FromEnd;
		const double Yaw = Curve.GetYawAt(Distance);
		const FVector2D Point = Curve.GetPoint(Distance) + ShieldRailMath::GetRight(Yaw) * RailOffset;
		return OtherRails.ContainsByPredicate([&](const FShieldRailCurve& Other)
		{
			double Gap = 0.0;
			const double Nearest = Other.GetNearestDistance(Point, Gap);
			return Gap < ShieldRailKit::RailWidth && Nearest > 0.0 && Nearest < Other.GetLength() &&
				FMath::Abs(FMath::Sin(Other.GetYawAt(Nearest) - Yaw)) <= LargestSine;
		});
	};
	// A rail that crosses at the end of the bend does not count; that is what frogs are for.
	const double SameWaySine = FMath::Sin(FMath::DegreesToRadians(SmallestFrogDegrees));
	if (Length <= Step || not GetIsShared(Step, SameWaySine))
	{
		return 0.0;
	}
	double Shared = Step;
	while (Shared < Length && GetIsShared(Shared, 1.0))
	{
		Shared += Step;
	}
	return FMath::Min(Shared, Length);
}

void FShieldRailJunctionLayout::AddBendRail(
	const int32 LineIndex, const double RailOffset, TArray<FShieldRailPiece>& OutPieces) const
{
	using namespace ShieldRailJunctionLayoutPrivate;
	const FLine& Line = M_Lines[LineIndex];
	const double RailStart = GetSharedRailLength(LineIndex, RailOffset, true);
	const double RailEnd = Line.Curve.GetLength() - GetSharedRailLength(LineIndex, RailOffset, false);
	double SegmentStart = 0.0;
	for (const FShieldRailSegment& Segment : Line.Curve.Segments)
	{
		const double PartStart = FMath::Max(RailStart, SegmentStart);
		const double PartLength = FMath::Min(RailEnd, SegmentStart + Segment.Length) - PartStart;
		SegmentStart += Segment.Length;
		if (PartLength < SmallestLine)
		{
			continue;
		}
		const int32 PieceCount = FMath::Max(1, FMath::RoundToInt32(PartLength / ShieldRailKit::PieceLength));
		for (int32 PieceIndex = 0; PieceIndex < PieceCount; ++PieceIndex)
		{
			const double From = PartStart + PartLength * PieceIndex / PieceCount;
			const double To = PartStart + PartLength * (PieceIndex + 1) / PieceCount;
			FShieldRailPiece Rail = ShieldRailLayoutParts::MakeBentPiece(
				EShieldRailPieceType::RailSingle_400, Line.Look, Line.Curve, From, To, 0.0);
			// The outer rail is longer than the centre line, the inner one shorter.
			const double Stretch = 1.0 - Segment.Curvature * RailOffset;
			Rail.Start += FVector(ShieldRailMath::GetRight(Line.Curve.GetYawAt(From)) * RailOffset, 0.0);
			Rail.End += FVector(ShieldRailMath::GetRight(Line.Curve.GetYawAt(To)) * RailOffset, 0.0);
			Rail.StartTangent *= FVector(Stretch, Stretch, 1.0);
			Rail.EndTangent *= FVector(Stretch, Stretch, 1.0);
			OutPieces.Add(Rail);
		}
	}
}

void FShieldRailJunctionLayout::AddArmSleepers(
	const FLine& Line, const FShieldRailArmSpan& Span, TArray<FSleeper>& OutSleepers) const
{
	const FShieldRailStretch* Stretch = M_Network.FindStretch(Span.StretchId);
	const FShieldRailTrack* Track = Stretch == nullptr ? nullptr : M_Network.FindTrack(Stretch->TrackId);
	const double LineEnd = Line.ArmStart + Line.Curve.GetLength();
	const double From = FMath::Max(Line.ArmStart, Span.ArmStart) - Span.ArmStart;
	const double To = FMath::Min(LineEnd, Span.ArmStart + Span.Length) - Span.ArmStart;
	if (Track == nullptr || To - From < 1.0e-6)
	{
		return;
	}
	const double StretchFrom = Span.bRunsOutward ? From : Span.Length - To;
	const double StretchTo = Span.bRunsOutward ? To : Span.Length - From;
	const TArray<ShieldRailLayoutParts::FSleeperSpot> Spots = ShieldRailLayoutParts::GetSleeperSpots(
		Track->Phase + Stretch->TrackStart, StretchFrom, StretchTo);
	for (const ShieldRailLayoutParts::FSleeperSpot& Spot : Spots)
	{
		const double ArmDistance =
			Span.ArmStart + (Span.bRunsOutward ? Spot.Distance : Span.Length - Spot.Distance);
		if (not GetHasSleepers(Line.ArmIndex, ArmDistance))
		{
			continue;
		}
		FSleeper Sleeper;
		Sleeper.Distance = ArmDistance - Line.ArmStart;
		// Keeps facing along its track, so that a sleeper does not turn round when a junction takes it over.
		Sleeper.Yaw = Line.Curve.GetYawAt(Sleeper.Distance) + (Span.bRunsOutward ? 0.0 : UE_DOUBLE_PI);
		Sleeper.Look = GetIsCut(Line.ArmIndex, ArmDistance) ? EShieldRailLook::Cut : Line.Look;
		Sleeper.GridIndex = Spot.GridIndex;
		OutSleepers.Add(Sleeper);
	}
}

TArray<FShieldRailJunctionLayout::FSleeper> FShieldRailJunctionLayout::GetSleepers(const FLine& Line) const
{
	TArray<FSleeper> Sleepers;
	if (Line.ArmIndex != INDEX_NONE)
	{
		for (const FShieldRailArmSpan& Span : M_Arms[Line.ArmIndex].Spans)
		{
			AddArmSleepers(Line, Span, Sleepers);
		}
		Sleepers.StableSort([](const FSleeper& Left, const FSleeper& Right) { return Left.Distance < Right.Distance; });
		return Sleepers;
	}
	const double Length = Line.Curve.GetLength();
	const int32 SleeperCount = FMath::Max(1, FMath::RoundToInt32(Length / ShieldRailKit::SleeperSpacing));
	for (int32 SleeperIndex = 0; SleeperIndex < SleeperCount; ++SleeperIndex)
	{
		FSleeper Sleeper;
		Sleeper.Distance = (SleeperIndex + 0.5) * Length / SleeperCount;
		Sleeper.Yaw = Line.Curve.GetYawAt(Sleeper.Distance);
		Sleeper.Look = Line.Look;
		Sleeper.GridIndex = SleeperIndex;
		Sleepers.Add(Sleeper);
	}
	return Sleepers;
}

FVector2D FShieldRailJunctionLayout::GetSleeperReach(
	const int32 LineIndex, const FSleeper& Sleeper, EShieldRailLook& InOutLook) const
{
	using namespace ShieldRailJunctionLayoutPrivate;
	constexpr double HalfLength = ShieldRailKit::SleeperLength * 0.5;
	const FVector2D Location = M_Lines[LineIndex].Curve.GetPoint(Sleeper.Distance);
	const FVector2D Aside = ShieldRailMath::GetRight(Sleeper.Yaw);
	const FShieldRailCurve Across = FShieldRailCurve::MakeStraight(
		Location - Aside * LargestCarryOffset, Location + Aside * LargestCarryOffset);
	FVector2D Reach(-HalfLength, HalfLength);
	for (int32 LaterLine = LineIndex + 1; LaterLine < M_Lines.Num(); ++LaterLine)
	{
		const FLine& Later = M_Lines[LaterLine];
		for (const FShieldRailCurveCrossing& Crossing : FShieldRailCurve::GetCrossings(Across, Later.Curve))
		{
			const double Offset = Crossing.FirstDistance - LargestCarryOffset;
			const double Skew = FMath::Abs(FMath::Sin(Later.Curve.GetYawAt(Crossing.SecondDistance) - Sleeper.Yaw));
			if (Skew > LargestCarrySine || FMath::Abs(Offset) < SmallestCarryOffset)
			{
				continue;
			}
			Reach.X = FMath::Min(Reach.X, Offset - HalfLength);
			Reach.Y = FMath::Max(Reach.Y, Offset + HalfLength);
			if (Later.Look == EShieldRailLook::Planned && InOutLook == EShieldRailLook::Built)
			{
				InOutLook = EShieldRailLook::Planned;
			}
		}
	}
	if (Reach.Y - Reach.X > LongestSleeper)
	{
		const bool bIsLongerToRight = Reach.Y > -Reach.X;
		Reach = bIsLongerToRight
			        ? FVector2D(Reach.X, Reach.X + LongestSleeper)
			        : FVector2D(Reach.Y - LongestSleeper, Reach.Y);
	}
	return Reach;
}

void FShieldRailJunctionLayout::AddSleeperPiece(
	const int32 LineIndex, const FSleeper& Sleeper, TArray<FShieldRailPiece>& OutPieces)
{
	using namespace ShieldRailJunctionLayoutPrivate;
	const FShieldRailCurve& Curve = M_Lines[LineIndex].Curve;
	const FVector Location = Curve.GetLocation(Sleeper.Distance);
	FFootprint Footprint;
	Footprint.Centre = FVector2D(Location);
	Footprint.Along = ShieldRailMath::GetDirection(Sleeper.Yaw);
	Footprint.HalfWidth = (ShieldRailKit::SleeperWidth - WidthSlack) * 0.5;
	Footprint.HalfLength = (ShieldRailKit::SleeperLength - LengthSlack) * 0.5;
	const auto GetIsTaken = [this](const FFootprint& Wanted)
	{
		return M_Footprints.ContainsByPredicate([&Wanted](const FFootprint& Placed)
		{
			return Wanted.GetDoesOverlap(Placed);
		});
	};
	if (GetIsTaken(Footprint))
	{
		return;
	}
	// A sleeper can face back along its line, where it climbs the other way.
	const double Slope = ShieldRailLayoutParts::GetSlope(Curve, Sleeper.Distance) *
		(FMath::Cos(Sleeper.Yaw - Curve.GetYawAt(Sleeper.Distance)) > 0.0 ? 1.0 : -1.0);
	EShieldRailLook LongLook = Sleeper.Look;
	const FVector2D Reach = GetSleeperReach(LineIndex, Sleeper, LongLook);
	if (Reach.Y - Reach.X > ShieldRailKit::SleeperLength + 1.0)
	{
		const EShieldRailPieceType LongType = GetLongSleeper(Reach.Y - Reach.X);
		const double Offset = (Reach.X + Reach.Y) * 0.5;
		FFootprint LongFootprint = Footprint;
		LongFootprint.Centre += ShieldRailMath::GetRight(Sleeper.Yaw) * Offset;
		LongFootprint.HalfLength = (GetLongSleeperLength(LongType) - LengthSlack) * 0.5;
		if (not GetIsTaken(LongFootprint))
		{
			M_Footprints.Add(LongFootprint);
			OutPieces.Add(ShieldRailLayoutParts::MakeDetail(
				LongType, LongLook, FVector(LongFootprint.Centre, Location.Z), Sleeper.Yaw, Slope));
			return;
		}
	}
	M_Footprints.Add(Footprint);
	OutPieces.Add(ShieldRailLayoutParts::MakeDetail(
		ShieldRailLayoutParts::GetWornSleeper(Sleeper.GridIndex), Sleeper.Look, Location, Sleeper.Yaw, Slope));
}

void FShieldRailJunctionLayout::AddFrogs(
	const int32 FirstLine, const int32 SecondLine, TArray<FShieldRailPiece>& OutPieces)
{
	using namespace ShieldRailJunctionLayoutPrivate;
	const EShieldRailLook Look = GetSharedLook(M_Lines[FirstLine].Look, M_Lines[SecondLine].Look);
	for (const double FirstSide : {1.0, -1.0})
	{
		const FShieldRailCurve FirstRail =
			M_Lines[FirstLine].Curve.GetOffsetToRight(ShieldRailKit::HalfGauge * FirstSide);
		for (const double SecondSide : {1.0, -1.0})
		{
			const FShieldRailCurve SecondRail =
				M_Lines[SecondLine].Curve.GetOffsetToRight(ShieldRailKit::HalfGauge * SecondSide);
			for (const FShieldRailCurveCrossing& Crossing : FShieldRailCurve::GetCrossings(FirstRail, SecondRail))
			{
				FFrog Frog;
				Frog.Location = FirstRail.GetPoint(Crossing.FirstDistance);
				Frog.LineIndex = FirstLine;
				Frog.RailSide = FirstSide;
				Frog.RailYaw = FirstRail.GetYawAt(Crossing.FirstDistance);
				const double Turn = GetAcuteTurn(Frog.RailYaw, SecondRail.GetYawAt(Crossing.SecondDistance));
				Frog.Angle = FMath::Abs(FMath::RadiansToDegrees(Turn));
				const bool bIsTaken = M_Frogs.ContainsByPredicate([&Frog](const FFrog& Placed)
				{
					return FVector2D::Distance(Placed.Location, Frog.Location) < SmallestFrogSpacing;
				});
				if (Frog.Angle < SmallestFrogDegrees || bIsTaken)
				{
					continue;
				}
				M_Frogs.Add(Frog);
				double Gap = 0.0;
				const FShieldRailCurve& Centre = M_Lines[FirstLine].Curve;
				const double Height = Centre.GetHeight(Centre.GetNearestDistance(Frog.Location, Gap));
				OutPieces.Add(ShieldRailLayoutParts::MakeDetail(
					GetFrogType(Frog.Angle), Look, FVector(Frog.Location, Height), Frog.RailYaw + Turn * 0.5));
			}
		}
	}
}

void FShieldRailJunctionLayout::AddGuardRails(TArray<FShieldRailPiece>& OutPieces) const
{
	using namespace ShieldRailJunctionLayoutPrivate;
	for (const FFrog& Frog : M_Frogs)
	{
		const FLine& Line = M_Lines[Frog.LineIndex];
		if (not M_MainArms.Contains(Line.ArmIndex) || Frog.Angle > LargestGuardedDegrees)
		{
			continue;
		}
		double Gap = 0.0;
		const double Distance = Line.Curve.GetNearestDistance(Frog.Location, Gap);
		// On the rail opposite the frog; the mesh stands to the right of it, which has to be the inside of the track.
		const FVector2D ToFrog = ShieldRailMath::GetRight(Frog.RailYaw) * Frog.RailSide;
		const FVector2D Location = Line.Curve.GetPoint(Distance) - ToFrog * ShieldRailKit::HalfGauge;
		const FVector2D GuardLocation = Location + ToFrog * GuardToRail;
		const bool bIsTaken = M_Frogs.ContainsByPredicate([&GuardLocation](const FFrog& Other)
		{
			return FVector2D::Distance(Other.Location, GuardLocation) < SmallestGuardToFrog;
		});
		if (not bIsTaken)
		{
			OutPieces.Add(ShieldRailLayoutParts::MakeDetail(
				EShieldRailPieceType::GuardRail_300, Line.Look, FVector(Location, Line.Curve.GetHeight(Distance)),
				Frog.RailYaw + (Frog.RailSide > 0.0 ? 0.0 : UE_DOUBLE_PI)));
		}
	}
}

void FShieldRailJunctionLayout::AddSwitchStand(const int32 ArmIndex, TArray<FShieldRailPiece>& OutPieces) const
{
	const FShieldRailRoute* LongestBend = nullptr;
	int32 RouteCount = 0;
	for (const FShieldRailRoute& Route : M_Junction.Routes)
	{
		if (not Route.GetUsesArm(ArmIndex))
		{
			continue;
		}
		++RouteCount;
		LongestBend = LongestBend == nullptr || Route.Trim > LongestBend->Trim ? &Route : LongestBend;
	}
	// Track only branches where an arm has two ways to go.
	if (RouteCount < 2 || LongestBend->Trim <= 0.0 || not GetHasSleepers(ArmIndex, LongestBend->Trim))
	{
		return;
	}
	const TArray<FShieldRailArm>& Arms = M_Junction.GetArms();
	const FShieldRailArm& Other =
		Arms[LongestBend->FirstArm == ArmIndex ? LongestBend->SecondArm : LongestBend->FirstArm];
	const FShieldRailCurve& Curve = Arms[ArmIndex].Curve;
	const double Distance = LongestBend->Trim;
	const double Yaw = Curve.GetYawAt(Distance);
	const FVector2D ToOther = Other.Curve.GetPoint(FMath::Min(Other.Length, Distance)) - Curve.GetPoint(Distance);
	const bool bIsBranchRight = FVector2D::CrossProduct(ShieldRailMath::GetDirection(Yaw), ToOther) > 0.0;
	// Its rods reach across the track; the stand is to the right of it and belongs on the side without a branch.
	const double PointsDistance = FMath::Max(0.0, Distance - ShieldRailJunctionLayoutPrivate::BendStartToPoints);
	OutPieces.Add(ShieldRailLayoutParts::MakeDetailOnTrack(
		EShieldRailPieceType::SwitchStand, GetArmLook(ArmIndex), Curve, PointsDistance, bIsBranchRight));
}

void FShieldRailJunctionLayout::AddSignal(const int32 ArmIndex, TArray<FShieldRailPiece>& OutPieces) const
{
	const TArray<FShieldRailArm>& Arms = M_Junction.GetArms();
	if (M_MainArms.Contains(ArmIndex) || Arms.Num() < 3)
	{
		return;
	}
	const FShieldRailCurve& Curve = Arms[ArmIndex].Curve;
	const double Distance = FMath::Min(M_SleeperZones[ArmIndex], Arms[ArmIndex].Length);
	const double Yaw = Curve.GetYawAt(Distance);
	const FVector Aside(ShieldRailMath::GetRight(Yaw) * ShieldRailJunctionLayoutPrivate::SignalOffset, 0.0);
	OutPieces.Add(ShieldRailLayoutParts::MakeDetail(
		EShieldRailPieceType::Signal, GetArmLook(ArmIndex), Curve.GetLocation(Distance) + Aside, Yaw));
}
