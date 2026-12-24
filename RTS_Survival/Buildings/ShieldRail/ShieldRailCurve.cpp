// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailCurve.h"

namespace ShieldRailCurvePrivate
{
	constexpr double StraightCurvature = 1.0e-9;
	constexpr double SmallestPart = 1.0e-3;
	constexpr double SmallestAngle = 1.0e-6;
	// A meeting this little outside the end of a segment still counts.
	constexpr double EndTolerance = 1.0e-3;

	/** @return How far along an arc a point of its circle lies. */
	double GetArcDistance(const FShieldRailSegment& Arc, const FVector2D& Point, const double NegativeTolerance)
	{
		const FVector2D Centre = Arc.GetArcCentre();
		const FVector2D FromCentre = Arc.Start - Centre;
		const FVector2D ToPoint = Point - Centre;
		double Angle = FMath::Atan2(FVector2D::CrossProduct(FromCentre, ToPoint), FVector2D::DotProduct(FromCentre, ToPoint));
		Angle *= Arc.Curvature > 0.0 ? 1.0 : -1.0;
		if (Angle < -NegativeTolerance)
		{
			Angle += UE_DOUBLE_TWO_PI;
		}
		return FMath::Max(0.0, Angle) / FMath::Abs(Arc.Curvature);
	}

	void AddIfOnBoth(
		const FShieldRailSegment& First, const FShieldRailSegment& Second,
		const double FirstDistance, const double SecondDistance, TArray<FShieldRailCurveCrossing>& OutCrossings)
	{
		if (FirstDistance < -EndTolerance || FirstDistance > First.Length + EndTolerance ||
			SecondDistance < -EndTolerance || SecondDistance > Second.Length + EndTolerance)
		{
			return;
		}
		OutCrossings.Add({
			FMath::Clamp(FirstDistance, 0.0, First.Length), FMath::Clamp(SecondDistance, 0.0, Second.Length)
		});
	}

	void AddStraightCrossing(
		const FShieldRailSegment& First, const FShieldRailSegment& Second, TArray<FShieldRailCurveCrossing>& OutCrossings)
	{
		const FVector2D FirstDirection = ShieldRailMath::GetDirection(First.Yaw);
		const FVector2D SecondDirection = ShieldRailMath::GetDirection(Second.Yaw);
		const double Denominator = FVector2D::CrossProduct(FirstDirection, SecondDirection);
		if (FMath::Abs(Denominator) < SmallestAngle)
		{
			return;
		}
		const FVector2D Between = Second.Start - First.Start;
		AddIfOnBoth(First, Second, FVector2D::CrossProduct(Between, SecondDirection) / Denominator,
		            FVector2D::CrossProduct(Between, FirstDirection) / Denominator, OutCrossings);
	}

	void AddStraightArcCrossings(
		const FShieldRailSegment& Straight, const FShieldRailSegment& Arc, const bool bStraightIsFirst,
		TArray<FShieldRailCurveCrossing>& OutCrossings)
	{
		const FVector2D Direction = ShieldRailMath::GetDirection(Straight.Yaw);
		const FVector2D ToCentre = Arc.GetArcCentre() - Straight.Start;
		const double Radius = 1.0 / FMath::Abs(Arc.Curvature);
		const double Along = FVector2D::DotProduct(ToCentre, Direction);
		const double Aside = FVector2D::CrossProduct(Direction, ToCentre);
		if (FMath::Abs(Aside) > Radius)
		{
			return;
		}
		const double HalfChord = FMath::Sqrt(FMath::Max(0.0, Radius * Radius - Aside * Aside));
		const int32 SideCount = HalfChord > SmallestAngle ? 2 : 1;
		for (int32 Side = 0; Side < SideCount; ++Side)
		{
			const double StraightDistance = Along + (Side == 0 ? -HalfChord : HalfChord);
			const double ArcDistance = GetArcDistance(Arc, Straight.Start + Direction * StraightDistance, 1.0e-7);
			if (bStraightIsFirst)
			{
				AddIfOnBoth(Straight, Arc, StraightDistance, ArcDistance, OutCrossings);
			}
			else
			{
				AddIfOnBoth(Arc, Straight, ArcDistance, StraightDistance, OutCrossings);
			}
		}
	}

	void AddArcCrossings(
		const FShieldRailSegment& First, const FShieldRailSegment& Second, TArray<FShieldRailCurveCrossing>& OutCrossings)
	{
		const FVector2D FirstCentre = First.GetArcCentre();
		const FVector2D Between = Second.GetArcCentre() - FirstCentre;
		const double FirstRadius = 1.0 / FMath::Abs(First.Curvature);
		const double SecondRadius = 1.0 / FMath::Abs(Second.Curvature);
		const double Gap = Between.Size();
		if (Gap < SmallestPart || Gap > FirstRadius + SecondRadius || Gap < FMath::Abs(FirstRadius - SecondRadius))
		{
			return;
		}
		const double Along = (Gap * Gap + FirstRadius * FirstRadius - SecondRadius * SecondRadius) / (2.0 * Gap);
		const double Aside = FMath::Sqrt(FMath::Max(0.0, FirstRadius * FirstRadius - Along * Along));
		const FVector2D Direction = Between / Gap;
		const FVector2D Perpendicular(-Direction.Y, Direction.X);
		const int32 SideCount = Aside > SmallestAngle ? 2 : 1;
		for (int32 Side = 0; Side < SideCount; ++Side)
		{
			const FVector2D Point = FirstCentre + Direction * Along + Perpendicular * (Side == 0 ? Aside : -Aside);
			AddIfOnBoth(First, Second, GetArcDistance(First, Point, 1.0e-7), GetArcDistance(Second, Point, 1.0e-7),
			            OutCrossings);
		}
	}

	void AddSegmentCrossings(
		const FShieldRailSegment& First, const FShieldRailSegment& Second, TArray<FShieldRailCurveCrossing>& OutCrossings)
	{
		if (First.GetIsBend() && Second.GetIsBend())
		{
			AddArcCrossings(First, Second, OutCrossings);
			return;
		}
		if (First.GetIsBend())
		{
			AddStraightArcCrossings(Second, First, false, OutCrossings);
			return;
		}
		if (Second.GetIsBend())
		{
			AddStraightArcCrossings(First, Second, true, OutCrossings);
			return;
		}
		AddStraightCrossing(First, Second, OutCrossings);
	}
}

FVector2D ShieldRailMath::GetDirection(const double Yaw)
{
	return FVector2D(FMath::Cos(Yaw), FMath::Sin(Yaw));
}

FVector2D ShieldRailMath::GetRight(const double Yaw)
{
	return FVector2D(-FMath::Sin(Yaw), FMath::Cos(Yaw));
}

double ShieldRailMath::GetYaw(const FVector2D& Direction)
{
	return FMath::Atan2(Direction.Y, Direction.X);
}

double ShieldRailMath::WrapAngle(const double Angle)
{
	return FMath::Atan2(FMath::Sin(Angle), FMath::Cos(Angle));
}

double ShieldRailMath::GetDistanceToStretch(const FVector2D& Point, const FVector2D& Start, const FVector2D& End)
{
	const FVector2D Along = End - Start;
	const double Alpha = FMath::Clamp(
		FVector2D::DotProduct(Point - Start, Along) / FMath::Max(Along.SizeSquared(), 1.0e-9), 0.0, 1.0);
	return FVector2D::Distance(Start + Along * Alpha, Point);
}

bool ShieldRailMath::GetDoStretchesCross(
	const FVector2D& FirstStart, const FVector2D& FirstEnd, const FVector2D& SecondStart, const FVector2D& SecondEnd)
{
	const FVector2D First = FirstEnd - FirstStart;
	const FVector2D Second = SecondEnd - SecondStart;
	const double Denominator = FVector2D::CrossProduct(First, Second);
	if (FMath::Abs(Denominator) < 1.0e-9)
	{
		return false;
	}
	const double FirstAlpha = FVector2D::CrossProduct(SecondStart - FirstStart, Second) / Denominator;
	const double SecondAlpha = FVector2D::CrossProduct(SecondStart - FirstStart, First) / Denominator;
	return FirstAlpha >= 0.0 && FirstAlpha <= 1.0 && SecondAlpha >= 0.0 && SecondAlpha <= 1.0;
}

bool FShieldRailSegment::GetIsBend() const
{
	return FMath::Abs(Curvature) >= ShieldRailCurvePrivate::StraightCurvature;
}

FVector2D FShieldRailSegment::GetPoint(const double Distance) const
{
	if (not GetIsBend())
	{
		return Start + ShieldRailMath::GetDirection(Yaw) * Distance;
	}
	const double EndYaw = GetYawAt(Distance);
	return Start + FVector2D(FMath::Sin(EndYaw) - FMath::Sin(Yaw), FMath::Cos(Yaw) - FMath::Cos(EndYaw)) / Curvature;
}

FVector2D FShieldRailSegment::GetArcCentre() const
{
	return Start + ShieldRailMath::GetRight(Yaw) / Curvature;
}

FShieldRailSegment FShieldRailSegment::GetPart(const double From, const double To) const
{
	return {GetPoint(From), GetYawAt(From), To - From, Curvature};
}

FShieldRailSegment FShieldRailSegment::GetReversed() const
{
	return {GetPoint(Length), GetYawAt(Length) + UE_DOUBLE_PI, Length, -Curvature};
}

FShieldRailSegment FShieldRailSegment::GetOffsetToRight(const double Offset) const
{
	const double Stretch = 1.0 - Curvature * Offset;
	return {Start + ShieldRailMath::GetRight(Yaw) * Offset, Yaw, Length * Stretch, Curvature / Stretch};
}

double FShieldRailSegment::GetNearestDistance(const FVector2D& Point) const
{
	if (not GetIsBend())
	{
		return FMath::Clamp(FVector2D::DotProduct(Point - Start, ShieldRailMath::GetDirection(Yaw)), 0.0, Length);
	}
	const double Distance = ShieldRailCurvePrivate::GetArcDistance(*this, Point, 0.0);
	if (Distance <= Length)
	{
		return Distance;
	}
	return FVector2D::Distance(Point, Start) <= FVector2D::Distance(Point, GetPoint(Length)) ? 0.0 : Length;
}

FShieldRailSegment FShieldRailSegment::MakeStraight(const FVector2D& From, const FVector2D& To)
{
	return {From, ShieldRailMath::GetYaw(To - From), FVector2D::Distance(From, To), 0.0};
}

FShieldRailSegment FShieldRailSegment::MakeArcTo(const FVector2D& From, const double StartYaw, const FVector2D& To)
{
	const FVector2D Chord = To - From;
	const FVector2D Direction = ShieldRailMath::GetDirection(StartYaw);
	const double Turn = 2.0 * FMath::Atan2(
		FVector2D::CrossProduct(Direction, Chord), FVector2D::DotProduct(Direction, Chord));
	if (FMath::Abs(Turn) < ShieldRailCurvePrivate::SmallestAngle)
	{
		return {From, StartYaw, Chord.Size(), 0.0};
	}
	const double ArcLength = Chord.Size() * (Turn * 0.5) / FMath::Sin(Turn * 0.5);
	return {From, StartYaw, ArcLength, Turn / ArcLength};
}

FShieldRailCurve FShieldRailCurve::MakeStraight(const FVector2D& From, const FVector2D& To, const double Height)
{
	FShieldRailCurve Curve;
	Curve.Segments.Add(FShieldRailSegment::MakeStraight(From, To));
	Curve.Knots.Add({0.0, Height, Height});
	Curve.Knots.Add({Curve.GetLength(), Height, Height});
	return Curve;
}

double FShieldRailCurve::GetLength() const
{
	double Length = 0.0;
	for (const FShieldRailSegment& Segment : Segments)
	{
		Length += Segment.Length;
	}
	return Length;
}

int32 FShieldRailCurve::FindSegment(double& InOutDistance) const
{
	for (int32 SegmentIndex = 0; SegmentIndex < Segments.Num(); ++SegmentIndex)
	{
		const double SegmentLength = Segments[SegmentIndex].Length;
		if (InOutDistance <= SegmentLength || SegmentIndex == Segments.Num() - 1)
		{
			InOutDistance = FMath::Clamp(InOutDistance, 0.0, SegmentLength);
			return SegmentIndex;
		}
		InOutDistance -= SegmentLength;
	}
	return INDEX_NONE;
}

FVector2D FShieldRailCurve::GetPoint(const double Distance) const
{
	double SegmentDistance = Distance;
	const int32 SegmentIndex = FindSegment(SegmentDistance);
	return SegmentIndex == INDEX_NONE ? FVector2D::ZeroVector : Segments[SegmentIndex].GetPoint(SegmentDistance);
}

double FShieldRailCurve::GetYawAt(const double Distance) const
{
	double SegmentDistance = Distance;
	const int32 SegmentIndex = FindSegment(SegmentDistance);
	return SegmentIndex == INDEX_NONE ? 0.0 : Segments[SegmentIndex].GetYawAt(SegmentDistance);
}

double FShieldRailCurve::GetCurvatureAt(const double Distance) const
{
	double SegmentDistance = Distance;
	const int32 SegmentIndex = FindSegment(SegmentDistance);
	return SegmentIndex == INDEX_NONE ? 0.0 : Segments[SegmentIndex].Curvature;
}

FShieldRailHeightKnot FShieldRailCurve::GetKnotAt(const double Distance) const
{
	if (Knots.IsEmpty())
	{
		return {Distance, 0.0, 0.0};
	}
	if (Distance <= Knots[0].Distance)
	{
		return {Distance, Knots[0].Height, Knots[0].Ground};
	}
	for (int32 KnotIndex = 1; KnotIndex < Knots.Num(); ++KnotIndex)
	{
		const FShieldRailHeightKnot& Next = Knots[KnotIndex];
		if (Distance > Next.Distance)
		{
			continue;
		}
		const FShieldRailHeightKnot& Previous = Knots[KnotIndex - 1];
		const double Alpha = (Distance - Previous.Distance) / FMath::Max(Next.Distance - Previous.Distance, 1.0e-6);
		return {
			Distance, FMath::Lerp(Previous.Height, Next.Height, Alpha), FMath::Lerp(Previous.Ground, Next.Ground, Alpha)
		};
	}
	return {Distance, Knots.Last().Height, Knots.Last().Ground};
}

double FShieldRailCurve::GetHeight(const double Distance) const
{
	return GetKnotAt(Distance).Height;
}

double FShieldRailCurve::GetGround(const double Distance) const
{
	return GetKnotAt(Distance).Ground;
}

FVector FShieldRailCurve::GetLocation(const double Distance) const
{
	return FVector(GetPoint(Distance), GetHeight(Distance));
}

FVector FShieldRailCurve::GetDirection3D(const double Distance) const
{
	constexpr double HalfSample = 50.0;
	const double From = FMath::Max(0.0, Distance - HalfSample);
	const double To = FMath::Min(GetLength(), Distance + HalfSample);
	const double Slope = To - From > 1.0 ? (GetHeight(To) - GetHeight(From)) / (To - From) : 0.0;
	return FVector(ShieldRailMath::GetDirection(GetYawAt(Distance)), Slope).GetSafeNormal();
}

double FShieldRailCurve::GetSmallestRadius() const
{
	double LargestCurvature = ShieldRailCurvePrivate::StraightCurvature;
	for (const FShieldRailSegment& Segment : Segments)
	{
		LargestCurvature = FMath::Max(LargestCurvature, FMath::Abs(Segment.Curvature));
	}
	return 1.0 / LargestCurvature;
}

FShieldRailCurve FShieldRailCurve::GetPart(const double From, const double To) const
{
	using namespace ShieldRailCurvePrivate;
	FShieldRailCurve Part;
	double SegmentStart = 0.0;
	for (const FShieldRailSegment& Segment : Segments)
	{
		const double PartFrom = FMath::Max(From, SegmentStart) - SegmentStart;
		const double PartTo = FMath::Min(To, SegmentStart + Segment.Length) - SegmentStart;
		if (PartTo - PartFrom > SmallestPart)
		{
			Part.Segments.Add(Segment.GetPart(PartFrom, PartTo));
		}
		SegmentStart += Segment.Length;
	}
	if (Part.Segments.IsEmpty())
	{
		Part.Segments.Add({GetPoint(From), GetYawAt(From), 0.0, 0.0});
	}
	if (Knots.IsEmpty())
	{
		return Part;
	}
	const FShieldRailHeightKnot FirstKnot = GetKnotAt(From);
	const FShieldRailHeightKnot LastKnot = GetKnotAt(To);
	Part.Knots.Add({0.0, FirstKnot.Height, FirstKnot.Ground});
	for (const FShieldRailHeightKnot& Knot : Knots)
	{
		if (Knot.Distance > From + SmallestPart && Knot.Distance < To - SmallestPart)
		{
			Part.Knots.Add({Knot.Distance - From, Knot.Height, Knot.Ground});
		}
	}
	Part.Knots.Add({To - From, LastKnot.Height, LastKnot.Ground});
	return Part;
}

FShieldRailCurve FShieldRailCurve::GetReversed() const
{
	const double Length = GetLength();
	FShieldRailCurve Reversed;
	for (int32 SegmentIndex = Segments.Num() - 1; SegmentIndex >= 0; --SegmentIndex)
	{
		Reversed.Segments.Add(Segments[SegmentIndex].GetReversed());
	}
	for (int32 KnotIndex = Knots.Num() - 1; KnotIndex >= 0; --KnotIndex)
	{
		const FShieldRailHeightKnot& Knot = Knots[KnotIndex];
		Reversed.Knots.Add({Length - Knot.Distance, Knot.Height, Knot.Ground});
	}
	return Reversed;
}

FShieldRailCurve FShieldRailCurve::GetOffsetToRight(const double Offset) const
{
	FShieldRailCurve Moved;
	for (const FShieldRailSegment& Segment : Segments)
	{
		Moved.Segments.Add(Segment.GetOffsetToRight(Offset));
	}
	return Moved;
}

void FShieldRailCurve::Append(const FShieldRailCurve& Next)
{
	const double Length = GetLength();
	const bool bSkipsFirstKnot = not Knots.IsEmpty();
	Segments.Append(Next.Segments);
	for (int32 KnotIndex = bSkipsFirstKnot ? 1 : 0; KnotIndex < Next.Knots.Num(); ++KnotIndex)
	{
		const FShieldRailHeightKnot& Knot = Next.Knots[KnotIndex];
		Knots.Add({Knot.Distance + Length, Knot.Height, Knot.Ground});
	}
}

void FShieldRailCurve::MergeSplitSegments()
{
	constexpr double SameYaw = 1.0e-6;
	for (int32 SegmentIndex = Segments.Num() - 1; SegmentIndex >= 1; --SegmentIndex)
	{
		FShieldRailSegment& Previous = Segments[SegmentIndex - 1];
		const FShieldRailSegment& Segment = Segments[SegmentIndex];
		const bool bIsSameLine =
			FMath::Abs(Previous.Curvature - Segment.Curvature) < ShieldRailCurvePrivate::StraightCurvature &&
			FMath::Abs(ShieldRailMath::WrapAngle(Previous.GetYawAt(Previous.Length) - Segment.Yaw)) < SameYaw;
		if (bIsSameLine)
		{
			Previous.Length += Segment.Length;
			Segments.RemoveAt(SegmentIndex);
		}
	}
}

double FShieldRailCurve::GetNearestDistance(const FVector2D& Point, double& OutGap) const
{
	constexpr double SameGap = 1.0e-9;
	OutGap = TNumericLimits<double>::Max();
	double Nearest = 0.0;
	double SegmentStart = 0.0;
	for (const FShieldRailSegment& Segment : Segments)
	{
		const double Distance = Segment.GetNearestDistance(Point);
		const double Gap = FVector2D::Distance(Segment.GetPoint(Distance), Point);
		if (Gap < OutGap - SameGap)
		{
			OutGap = Gap;
			Nearest = SegmentStart + Distance;
		}
		SegmentStart += Segment.Length;
	}
	return Nearest;
}

double FShieldRailCurve::GetGapTo(const FVector2D& Point) const
{
	double Gap = 0.0;
	GetNearestDistance(Point, Gap);
	return Gap;
}

void FShieldRailCurve::InsertKnot(const double Distance)
{
	if (Distance <= ShieldRailCurvePrivate::SmallestPart ||
		Distance >= GetLength() - ShieldRailCurvePrivate::SmallestPart)
	{
		return;
	}
	const FShieldRailHeightKnot NewKnot = GetKnotAt(Distance);
	int32 InsertIndex = 0;
	while (InsertIndex < Knots.Num() && Knots[InsertIndex].Distance < Distance)
	{
		++InsertIndex;
	}
	if (Knots.IsValidIndex(InsertIndex) && FMath::IsNearlyEqual(Knots[InsertIndex].Distance, Distance, 1.0e-3))
	{
		return;
	}
	Knots.Insert(NewKnot, InsertIndex);
}

void FShieldRailCurve::PinHeight(const double Distance, const double Height, const double FallOff)
{
	constexpr double SameHeight = 0.01;
	const double Change = Height - GetHeight(Distance);
	if (FMath::Abs(Change) < SameHeight || FallOff <= 0.0)
	{
		return;
	}
	if (Knots.IsEmpty())
	{
		Knots.Add({0.0, 0.0, 0.0});
		Knots.Add({GetLength(), 0.0, 0.0});
	}
	InsertKnot(Distance - FallOff);
	InsertKnot(Distance);
	InsertKnot(Distance + FallOff);
	for (FShieldRailHeightKnot& Knot : Knots)
	{
		Knot.Height += Change * FMath::Max(0.0, 1.0 - FMath::Abs(Knot.Distance - Distance) / FallOff);
	}
}

TArray<FShieldRailCurveCrossing> FShieldRailCurve::GetCrossings(
	const FShieldRailCurve& First, const FShieldRailCurve& Second)
{
	TArray<FShieldRailCurveCrossing> Crossings;
	double FirstStart = 0.0;
	for (const FShieldRailSegment& FirstSegment : First.Segments)
	{
		double SecondStart = 0.0;
		for (const FShieldRailSegment& SecondSegment : Second.Segments)
		{
			const int32 FirstNew = Crossings.Num();
			ShieldRailCurvePrivate::AddSegmentCrossings(FirstSegment, SecondSegment, Crossings);
			for (int32 CrossingIndex = FirstNew; CrossingIndex < Crossings.Num(); ++CrossingIndex)
			{
				Crossings[CrossingIndex].FirstDistance += FirstStart;
				Crossings[CrossingIndex].SecondDistance += SecondStart;
			}
			SecondStart += SecondSegment.Length;
		}
		FirstStart += FirstSegment.Length;
	}
	Crossings.StableSort([](const FShieldRailCurveCrossing& Left, const FShieldRailCurveCrossing& Right)
	{
		return Left.FirstDistance < Right.FirstDistance;
	});
	return Crossings;
}

bool FShieldRailCurve::GetDoSegmentsMeet(const FShieldRailSegment& First, const FShieldRailSegment& Second)
{
	TArray<FShieldRailCurveCrossing> Crossings;
	ShieldRailCurvePrivate::AddSegmentCrossings(First, Second, Crossings);
	return not Crossings.IsEmpty();
}

bool FShieldRailCurve::MakeBiarc(
	const FVector2D& From, const double FromYaw, const FVector2D& To, const double ToYaw, FShieldRailCurve& OutCurve)
{
	constexpr double Smallest = 1.0e-6;
	constexpr double SameCurvature = 1.0e-7;
	const FVector2D FromDirection = ShieldRailMath::GetDirection(FromYaw);
	const FVector2D ToDirection = ShieldRailMath::GetDirection(ToYaw);
	const FVector2D Between = To - From;
	const double BetweenSquared = Between.SizeSquared();
	if (BetweenSquared < Smallest)
	{
		return false;
	}
	const double Bend = 2.0 * (1.0 - FVector2D::DotProduct(FromDirection, ToDirection));
	double TangentLength = 0.0;
	if (Bend < Smallest)
	{
		const double Along = FVector2D::DotProduct(Between, ToDirection);
		if (Along < Smallest)
		{
			return false;
		}
		TangentLength = BetweenSquared / (4.0 * Along);
	}
	else
	{
		const double Along = FVector2D::DotProduct(Between, FromDirection + ToDirection);
		TangentLength = (-Along + FMath::Sqrt(Along * Along + Bend * BetweenSquared)) / Bend;
	}
	const FVector2D Middle = (From + FromDirection * TangentLength + To - ToDirection * TangentLength) * 0.5;
	const FShieldRailSegment FirstArc = FShieldRailSegment::MakeArcTo(From, FromYaw, Middle);
	const FShieldRailSegment SecondArc = FShieldRailSegment::MakeArcTo(Middle, FirstArc.GetYawAt(FirstArc.Length), To);
	OutCurve = FShieldRailCurve();
	if (FMath::Abs(FirstArc.Curvature - SecondArc.Curvature) < SameCurvature)
	{
		OutCurve.Segments.Add({
			From, FromYaw, FirstArc.Length + SecondArc.Length, (FirstArc.Curvature + SecondArc.Curvature) * 0.5
		});
		return true;
	}
	OutCurve.Segments.Add(FirstArc);
	OutCurve.Segments.Add(SecondArc);
	return true;
}
