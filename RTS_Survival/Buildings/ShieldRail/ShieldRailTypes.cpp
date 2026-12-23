// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailTypes.h"

#include "ShieldRailCurve.h"

FShieldRailObstacle FShieldRailObstacle::MakePolygon(const TArray<FVector2D>& InCorners)
{
	FShieldRailObstacle Obstacle;
	Obstacle.Corners = InCorners;
	if (InCorners.IsEmpty())
	{
		return Obstacle;
	}
	for (const FVector2D& Corner : InCorners)
	{
		Obstacle.BoundsCentre += Corner;
	}
	Obstacle.BoundsCentre /= static_cast<double>(InCorners.Num());
	for (const FVector2D& Corner : InCorners)
	{
		Obstacle.BoundsRadius = FMath::Max(Obstacle.BoundsRadius, FVector2D::Distance(Obstacle.BoundsCentre, Corner));
	}
	return Obstacle;
}

FShieldRailObstacle FShieldRailObstacle::MakeBox(
	const FVector2D& Centre, const double YawDegrees, const FVector2D& HalfExtent)
{
	const FVector2D Forward = ShieldRailMath::GetDirection(FMath::DegreesToRadians(YawDegrees)) * HalfExtent.X;
	const FVector2D Right = ShieldRailMath::GetRight(FMath::DegreesToRadians(YawDegrees)) * HalfExtent.Y;
	return MakePolygon({
		Centre + Forward + Right, Centre - Forward + Right, Centre - Forward - Right, Centre + Forward - Right
	});
}

double FShieldRailObstacle::GetDistance(const FVector2D& Point) const
{
	bool bIsInside = false;
	double Nearest = TNumericLimits<double>::Max();
	for (int32 CornerIndex = 0; CornerIndex < Corners.Num(); ++CornerIndex)
	{
		const FVector2D& From = Corners[CornerIndex];
		const FVector2D& To = Corners[(CornerIndex + 1) % Corners.Num()];
		if ((From.Y > Point.Y) != (To.Y > Point.Y) &&
			Point.X < (To.X - From.X) * (Point.Y - From.Y) / (To.Y - From.Y) + From.X)
		{
			bIsInside = not bIsInside;
		}
		Nearest = FMath::Min(Nearest, ShieldRailMath::GetDistanceToStretch(Point, From, To));
	}
	return bIsInside ? 0.0 : Nearest;
}

bool FShieldRailObstacle::GetIsWithin(const FVector2D& Point, const double Clearance) const
{
	if (FVector2D::DistSquared(Point, BoundsCentre) > FMath::Square(BoundsRadius + Clearance))
	{
		return false;
	}
	return GetDistance(Point) < Clearance;
}

bool FShieldRailObstacle::GetIsStretchWithin(const FVector2D& Start, const FVector2D& End, const double Clearance) const
{
	if (Corners.IsEmpty() ||
		ShieldRailMath::GetDistanceToStretch(BoundsCentre, Start, End) > BoundsRadius + Clearance)
	{
		return false;
	}
	if (GetDistance(Start) < Clearance || GetDistance(End) < Clearance)
	{
		return true;
	}
	for (int32 CornerIndex = 0; CornerIndex < Corners.Num(); ++CornerIndex)
	{
		const FVector2D& From = Corners[CornerIndex];
		const FVector2D& To = Corners[(CornerIndex + 1) % Corners.Num()];
		if (ShieldRailMath::GetDistanceToStretch(From, Start, End) < Clearance ||
			ShieldRailMath::GetDoStretchesCross(Start, End, From, To))
		{
			return true;
		}
	}
	return false;
}

bool FShieldRailObstacle::GetDoesOverlap(const FShieldRailObstacle& Other, const double Clearance) const
{
	if (Corners.IsEmpty() || Other.Corners.IsEmpty())
	{
		return false;
	}
	for (int32 CornerIndex = 0; CornerIndex < Corners.Num(); ++CornerIndex)
	{
		if (Other.GetIsStretchWithin(Corners[CornerIndex], Corners[(CornerIndex + 1) % Corners.Num()], Clearance))
		{
			return true;
		}
	}
	// One may lie wholly inside the other.
	return GetDistance(Other.Corners[0]) <= 0.0 || Other.GetDistance(Corners[0]) <= 0.0;
}
