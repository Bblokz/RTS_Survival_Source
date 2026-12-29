// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailWheelReach.h"

#include "RTS_Survival/Buildings/ShieldRail/ShieldRailNetwork.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailTravel.h"
#include "ShieldRailWheelArm.h"

namespace ShieldRailWheelReachPrivate
{
	// Without new track, the track that is there shows up to so far from the mouse.
	constexpr double ShowReach = 6000.0;
}

double ShieldRailWheelReach::GetFanYaw(const double Side)
{
	using namespace ShieldRailWheelLayout;
	// How far the wheel lies beside the direction of the house changes by a degree or so with the length of the boom; this is
	// for a boom that is halfway out.
	const double Middle = (SmallestHubReach + GetFarthest() - WheelRadius) * 0.5;
	const double Beside = FMath::RadiansToDegrees(FMath::Asin((Hinge.Y + HubAcross) / Middle));
	return Side * (SmallestYaw + LargestYaw) * 0.5 + Beside;
}

double ShieldRailWheelReach::GetNearest()
{
	return ShieldRailWheelLayout::SmallestHubReach;
}

double ShieldRailWheelReach::GetFarthest()
{
	return FShieldRailWheelArm::GetLargestReach();
}

FVector2D ShieldRailWheelReach::GetPivot(const FTransform& Place)
{
	return FVector2D(Place.TransformPositionNoScale(FVector(ShieldRailWheelLayout::PivotAlong, 0.0, 0.0)));
}

double ShieldRailWheelReach::GetDistance(const FTransform& Place, const FVector2D& Point)
{
	const FVector2D FromPivot = Point - GetPivot(Place);
	const double Size = FromPivot.Size();
	const double Ring = FMath::Max(Size - GetFarthest(), GetNearest() - Size);
	double SinHalf;
	double CosHalf;
	FMath::SinCos(&SinHalf, &CosHalf, FMath::DegreesToRadians(HalfAngle));
	double Fan = UE_DOUBLE_BIG_NUMBER;
	for (const double Side : {1.0, -1.0})
	{
		const FVector2D Local = FromPivot.GetRotated(-(Place.Rotator().Yaw + GetFanYaw(Side)));
		Fan = FMath::Min(Fan, FMath::Abs(Local.Y) * CosHalf - Local.X * SinHalf);
	}
	return FMath::Max(Ring, Fan);
}

FShieldRailNetwork ShieldRailWheelReach::MakeFinished(const FShieldRailNetwork& Network)
{
	FShieldRailNetwork Finished = Network;
	for (const FShieldRailTrack& Track : Network.GetTracks())
	{
		if (not Track.bIsBuilt)
		{
			Finished.SetTrackBuilt(Track.Id, true);
		}
	}
	return Finished;
}

TArray<FTransform> ShieldRailWheelReach::PickPlaces(
	const FShieldRailNetwork& Network, const TArray<FShieldRailSpot>& Spots, const int32 NewTrackId, const FVector2D& Near)
{
	struct FChoice
	{
		FTransform Place;
		double Distance = 0.0;
	};
	TArray<FChoice> Choices;
	for (const FShieldRailSpot& Spot : Spots)
	{
		const FShieldRailStretch* Stretch = Network.FindStretch(Spot.StretchId);
		if (Stretch == nullptr)
		{
			continue;
		}
		FChoice Choice;
		Choice.Place = ShieldRailTravel::GetPlace(Network, Spot);
		Choice.Distance = FVector2D::Distance(FVector2D(Choice.Place.GetLocation()), Near);
		const bool bIsShown = NewTrackId == INDEX_NONE
			? Choice.Distance < ShieldRailWheelReachPrivate::ShowReach
			: Stretch->TrackId == NewTrackId;
		if (bIsShown)
		{
			Choices.Add(Choice);
		}
	}
	Choices.StableSort([](const FChoice& Left, const FChoice& Right)
	{
		return Left.Distance < Right.Distance;
	});
	TArray<FTransform> Places;
	for (int32 Index = 0; Index < FMath::Min(Choices.Num(), MostPlaces); ++Index)
	{
		Places.Add(Choices[Index].Place);
	}
	return Places;
}

TArray<FVector> ShieldRailWheelReach::FindOre(
	const TArray<FTransform>& Places, const TArray<FShieldRailOre>& Ore, const FVector2D& Near)
{
	TArray<FVector> Found;
	for (const FShieldRailOre& Field : Ore)
	{
		// The rule of the cart itself, which also looks at the height of the ore.
		const bool bIsInReach = Places.ContainsByPredicate([&Field](const FTransform& Place)
		{
			return ShieldRailWheelRules::FindOre(Place, {Field}) != INDEX_NONE;
		});
		if (bIsInReach)
		{
			Found.Add(Field.Location);
		}
	}
	Found.StableSort([&Near](const FVector& Left, const FVector& Right)
	{
		return FVector2D::DistSquared(FVector2D(Left), Near) < FVector2D::DistSquared(FVector2D(Right), Near);
	});
	Found.SetNum(FMath::Min(Found.Num(), MostOre));
	return Found;
}
