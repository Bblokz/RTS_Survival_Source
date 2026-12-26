// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailTrackMask.h"

#include "Engine/World.h"
#include "EngineUtils.h"
#include "ShieldRailBase.h"
#include "ShieldRailNetwork.h"

namespace ShieldRailTrackMaskPrivate
{
	constexpr double PointSpacing = 100.0;
}

FShieldRailTrackMask FShieldRailTrackMask::Make(const UWorld* World, const FVector2D& Centre, const double Radius)
{
	FShieldRailTrackMask Mask;
	if (not IsValid(World))
	{
		return Mask;
	}
	for (TActorIterator<AShieldRailBase> Base(World); Base; ++Base)
	{
		Mask.AddNetwork(Base->GetState().GetNetwork(), Centre, Radius);
	}
	return Mask;
}

bool FShieldRailTrackMask::GetIsSiteOnTrack(
	const UWorld* World, const FTransform& Site, const FVector2D& HalfExtent)
{
	const FVector2D Centre(Site.GetLocation());
	return Make(World, Centre, HalfExtent.Size()).GetIsOnTrack(Centre, Site.Rotator().Yaw, HalfExtent);
}

void FShieldRailTrackMask::AddNetwork(const FShieldRailNetwork& Network, const FVector2D& Centre, const double Radius)
{
	using namespace ShieldRailTrackMaskPrivate;
	const double Reach = Radius + ShieldRailKit::BedHalfWidthAtGround + PointSpacing;
	for (const FShieldRailStretch& Stretch : Network.GetStretches())
	{
		if (Stretch.Curve.GetGapTo(Centre) > Reach)
		{
			continue;
		}
		const double Length = Stretch.Curve.GetLength();
		const int32 StepCount = FMath::Max(1, FMath::CeilToInt32(Length / PointSpacing));
		for (int32 Step = 0; Step <= StepCount; ++Step)
		{
			const FVector2D Point = Stretch.Curve.GetPoint(Length * Step / StepCount);
			if (FVector2D::Distance(Point, Centre) <= Reach)
			{
				M_Points.Add(Point);
			}
		}
	}
}

bool FShieldRailTrackMask::GetIsOnTrack(
	const FVector2D& Centre, const double YawDegrees, const FVector2D& HalfExtent) const
{
	return M_Points.ContainsByPredicate([&](const FVector2D& Point)
	{
		const FVector2D Local = (Point - Centre).GetRotated(-YawDegrees);
		const FVector2D Outside(FMath::Max(FMath::Abs(Local.X) - HalfExtent.X, 0.0),
		                        FMath::Max(FMath::Abs(Local.Y) - HalfExtent.Y, 0.0));
		return Outside.SizeSquared() < FMath::Square(ShieldRailKit::BedHalfWidthAtGround);
	});
}
