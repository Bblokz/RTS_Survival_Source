// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * @brief The ground a lying body covers, seen from above: a capsule from head to feet. Crawling survivors steer by it,
 * as a lying man reaches about 90 cm either way from his pelvis.
 */
struct FRTSBodyFootprint
{
	FVector2D Start = FVector2D::ZeroVector;
	FVector2D End = FVector2D::ZeroVector;
	float RadiusCm = 0.f;

	/** @return Horizontal distance from a point to the edge of the body; negative inside it. */
	float GetDistanceTo(const FVector2D& Point) const
	{
		const FVector2D Segment = End - Start;
		const double LengthSquared = Segment.SizeSquared();
		const double Alpha = LengthSquared > UE_KINDA_SMALL_NUMBER
			                     ? FMath::Clamp(FVector2D::DotProduct(Point - Start, Segment) / LengthSquared, 0.0, 1.0)
			                     : 0.0;
		return static_cast<float>((Point - (Start + Segment * Alpha)).Size()) - RadiusCm;
	}

	/** @return Horizontal distance from the stretch From..To to the edge of the body; negative when it crosses it. */
	float GetDistanceToSegment(const FVector2D& From, const FVector2D& To) const
	{
		if (GetDoSegmentsCross(From, To, Start, End))
		{
			return -RadiusCm;
		}
		const float BetweenEnds = FMath::Min(GetDistanceTo(From), GetDistanceTo(To));
		const FRTSBodyFootprint Stretch{From, To, 0.f};
		const float FromBody = FMath::Min(Stretch.GetDistanceTo(Start), Stretch.GetDistanceTo(End)) - RadiusCm;
		return FMath::Min(BetweenEnds, FromBody);
	}

	FVector2D GetCentre() const { return (Start + End) * 0.5; }

private:
	static bool GetDoSegmentsCross(const FVector2D& A, const FVector2D& B, const FVector2D& C, const FVector2D& D)
	{
		const double AB_C = FVector2D::CrossProduct(B - A, C - A);
		const double AB_D = FVector2D::CrossProduct(B - A, D - A);
		const double CD_A = FVector2D::CrossProduct(D - C, A - C);
		const double CD_B = FVector2D::CrossProduct(D - C, B - C);
		return AB_C * AB_D < 0.0 && CD_A * CD_B < 0.0;
	}
};
