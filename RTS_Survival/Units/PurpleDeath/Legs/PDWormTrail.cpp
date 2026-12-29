// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDWormTrail.h"

namespace PDWormTrailPrivate
{
	// After this way the back is up again, however the body was turned.
	constexpr double RightsItself = 500.0;
	constexpr int32 TrimAtOnce = 32;
}

FVector FPDWormTrail::GetDirection(const FVector& From, const FVector& To, const FVector& Otherwise)
{
	const FVector Direction = (To - From).GetSafeNormal();
	return Direction.IsZero() ? Otherwise : Direction;
}

FVector FPDWormTrail::CarryUp(const FVector& Up, const FVector& Direction, const double Way)
{
	const FVector Sky = FVector::UpVector - Direction * Direction.Z;
	const FVector Wanted = Up + Sky * FMath::Min(Way / PDWormTrailPrivate::RightsItself, 1.0);
	const FVector Square = (Wanted - Direction * FVector::DotProduct(Wanted, Direction)).GetSafeNormal();
	if (not Square.IsZero())
	{
		return Square;
	}
	return FVector::CrossProduct(Direction, FMath::Abs(Direction.Y) < 0.9 ? FVector::RightVector : FVector::ForwardVector).GetSafeNormal();
}

void FPDWormTrail::Lay(const FVector& Head, const FVector& Direction, const double Length)
{
	M_Points.Reset();
	const int32 NumSteps = FMath::CeilToInt32(Length / Step);
	const FVector Up = CarryUp(FVector::UpVector, Direction, 0.0);
	for (int32 Index = 0; Index <= NumSteps; ++Index)
	{
		M_Points.Add({Head - Direction * (Step * (NumSteps - Index)), Up, Step * Index});
	}
}

void FPDWormTrail::MoveHead(const FVector& Position)
{
	const int32 Last = M_Points.Num() - 1;
	const FPDWormPoint Before = M_Points[Last - 1];
	const double Way = FVector::Dist(Before.Position, Position);
	const FVector Direction = GetDirection(Before.Position, Position, GetHeadDirection());
	const FPDWormPoint Here{Position, CarryUp(Before.Up, Direction, Way), Before.Distance + Way};
	// The last point moves with the head until it is a step away, then it stays.
	if (Way < Step || FVector::Dist(M_Points[Last].Position, Before.Position) < Step)
	{
		M_Points[Last] = Here;
		return;
	}
	const FPDWormPoint Fixed = M_Points[Last];
	const double Rest = FVector::Dist(Fixed.Position, Position);
	const FVector Onward = GetDirection(Fixed.Position, Position, Direction);
	M_Points.Add({Position, CarryUp(Fixed.Up, Onward, Rest), Fixed.Distance + Rest});
}

void FPDWormTrail::MoveTail(const FVector& Position)
{
	const FPDWormPoint First = M_Points[0];
	const FPDWormPoint Second = M_Points[1];
	const bool bIsFixed = FVector::Dist(First.Position, Second.Position) >= Step;
	const FPDWormPoint& Next = bIsFixed ? First : Second;
	const double Way = FVector::Dist(Next.Position, Position);
	if (bIsFixed && Way < UE_DOUBLE_KINDA_SMALL_NUMBER)
	{
		return;
	}
	const FVector Direction = GetDirection(Position, Next.Position, GetTailDirection());
	const FPDWormPoint Here{Position, CarryUp(Next.Up, Direction, Way), Next.Distance - Way};
	if (bIsFixed)
	{
		M_Points.Insert(Here, 0);
		return;
	}
	M_Points[0] = Here;
}

void FPDWormTrail::TrimTail(const double LongestWay)
{
	const double From = GetHead().Distance - LongestWay;
	int32 NumOld = 0;
	while (NumOld + 2 < M_Points.Num() && M_Points[NumOld + 1].Distance < From)
	{
		++NumOld;
	}
	// In portions, because the rest of the array moves up each time.
	if (NumOld >= PDWormTrailPrivate::TrimAtOnce)
	{
		M_Points.RemoveAt(0, NumOld);
	}
}

void FPDWormTrail::CutHead(const double Distance)
{
	if (Distance >= GetHead().Distance)
	{
		return;
	}
	const FPDWormPoint End = GetAt(Distance);
	while (M_Points.Num() > 1 && M_Points.Last().Distance >= Distance)
	{
		M_Points.Pop();
	}
	M_Points.Add(End);
}

void FPDWormTrail::Append(const TArray<FPDWormPoint>& Points)
{
	for (const FPDWormPoint& Point : Points)
	{
		const double Way = FVector::Dist(Point.Position, GetHead().Position);
		if (Way > UE_DOUBLE_KINDA_SMALL_NUMBER)
		{
			M_Points.Add({Point.Position, Point.Up, GetHead().Distance + Way});
		}
	}
}

double FPDWormTrail::GetLength() const
{
	return M_Points.IsEmpty() ? 0.0 : GetHead().Distance - M_Points[0].Distance;
}

FPDWormPoint FPDWormTrail::GetAt(const double Distance) const
{
	int32 Low = 0;
	int32 High = M_Points.Num() - 1;
	while (High - Low > 1)
	{
		const int32 Middle = (Low + High) / 2;
		(M_Points[Middle].Distance <= Distance ? Low : High) = Middle;
	}
	const FPDWormPoint& From = M_Points[Low];
	const FPDWormPoint& To = M_Points[High];
	const double Way = To.Distance - From.Distance;
	const double Share = Way > 0.0 ? FMath::Clamp((Distance - From.Distance) / Way, 0.0, 1.0) : 0.0;
	return {FMath::Lerp(From.Position, To.Position, Share), FMath::Lerp(From.Up, To.Up, Share).GetSafeNormal(),
		FMath::Lerp(From.Distance, To.Distance, Share)};
}

double FPDWormTrail::GetNearest(const FVector& Place, const double Length) const
{
	double Nearest = TNumericLimits<double>::Max();
	double Distance = GetHead().Distance;
	const double From = Distance - Length;
	for (int32 Index = M_Points.Num() - 2; Index >= 0 && M_Points[Index + 1].Distance > From; --Index)
	{
		const FVector Along = M_Points[Index + 1].Position - M_Points[Index].Position;
		const double Share = FMath::Clamp(FVector::DotProduct(Place - M_Points[Index].Position, Along) /
			FMath::Max(FVector::DotProduct(Along, Along), UE_DOUBLE_KINDA_SMALL_NUMBER), 0.0, 1.0);
		const double Away = FVector::Dist(M_Points[Index].Position + Along * Share, Place);
		if (Away < Nearest)
		{
			Nearest = Away;
			Distance = FMath::Lerp(M_Points[Index].Distance, M_Points[Index + 1].Distance, Share);
		}
	}
	return Distance;
}

FVector FPDWormTrail::GetHeadDirection() const
{
	const int32 Last = M_Points.Num() - 1;
	const bool bIsShort = FVector::Dist(M_Points[Last].Position, M_Points[Last - 1].Position) < 1.0 && Last >= 2;
	return GetDirection(M_Points[bIsShort ? Last - 2 : Last - 1].Position, M_Points[Last].Position, FVector::ForwardVector);
}

FVector FPDWormTrail::GetTailDirection() const
{
	const bool bIsShort = FVector::Dist(M_Points[0].Position, M_Points[1].Position) < 1.0 && M_Points.Num() > 2;
	return GetDirection(M_Points[0].Position, M_Points[bIsShort ? 2 : 1].Position, FVector::ForwardVector);
}
