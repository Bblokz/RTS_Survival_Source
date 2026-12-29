// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailSpur.h"

#include "UObject/Class.h"

#include "ShieldRailBranch.h"
#include "ShieldRailExit.h"
#include "ShieldRailNetwork.h"
#include "ShieldRailTravel.h"

DEFINE_LOG_CATEGORY_STATIC(LogShieldRailSpur, Log, All);

namespace ShieldRailSpurPrivate
{
	// The loop runs 450 from the edge; a detour for a rock takes it a little further.
	constexpr double LargestReach = 1600.0;
	// The bends to the loop begin this far inside the plate.
	constexpr double BendLengthOnPlate = 750.0;

	/** @param Inward From the edge where the spur comes in. */
	FVector2D GetPoint(const FShieldRailRegion& Region, const double Inward)
	{
		return Region.Centre +
			FVector2D(Inward - Region.HalfExtent.X, Region.SpurOffset).GetRotated(Region.YawDegrees);
	}

	bool GetStartsAt(const FShieldRailNetwork& Network, const FShieldRailTrack& Track, const FVector2D& Point)
	{
		const FShieldRailStretch* First = Network.FindStretchOnTrack(Track.Id, 0.0);
		return First != nullptr &&
			FVector2D::Distance(First->Curve.GetPoint(0.0), Point) < ShieldRailRules::SamePointTolerance;
	}

	const FShieldRailTrack* FindFrom(const FShieldRailNetwork& Network, const FVector2D& Point)
	{
		return Network.GetTracks().FindByPredicate([&Network, &Point](const FShieldRailTrack& Track)
		{
			return GetStartsAt(Network, Track, Point);
		});
	}

	bool GetBelongsTo(const FShieldRailNetwork& Network, const FShieldRailTrack& Track, const FShieldRailRegion& Region)
	{
		return (Region.GetHasSpur() && GetStartsAt(Network, Track, ShieldRailSpur::GetInnerEnd(Region))) ||
			(Region.GetHasSecondSpur() && GetStartsAt(Network, Track, ShieldRailSpur::GetSecondInnerEnd(Region)));
	}

	void Lay(const FVector2D& InnerEnd, const double YawDegrees, const double Length, const FShieldRailTerrain& Terrain,
	         FShieldRailNetwork& InOutNetwork)
	{
		if (FindFrom(InOutNetwork, InnerEnd) != nullptr)
		{
			return;
		}
		FShieldRailBranch Branch;
		Branch.InnerEnd = InnerEnd;
		Branch.YawDegrees = YawDegrees;
		Branch.LengthOnPlatform = Length;
		Branch.SlabLength = FMath::Max(0.0, Length - BendLengthOnPlate);
		Branch.LargestReach = LargestReach;
		Branch.Source = EShieldRailTrackSource::Spur;
		const EShieldRailRefusal Refusal = ShieldRailBranches::Lay(Branch, Terrain, InOutNetwork);
		UE_CLOG(Refusal != EShieldRailRefusal::None, LogShieldRailSpur, Verbose, TEXT("SHIELD_RAIL_NO_SPUR at=%s reason=%s"),
		        *InnerEnd.ToString(), *StaticEnum<EShieldRailRefusal>()->GetNameStringByValue(static_cast<int64>(Refusal)));
	}
}

FVector2D ShieldRailSpur::GetInnerEnd(const FShieldRailRegion& Region)
{
	return ShieldRailSpurPrivate::GetPoint(Region, Region.SpurLength);
}

FVector2D ShieldRailSpur::GetCarPlace(const FShieldRailRegion& Region)
{
	return ShieldRailSpurPrivate::GetPoint(Region, CarPlace);
}

FShieldRailObstacle ShieldRailSpur::GetKeptFree(const FShieldRailRegion& Region)
{
	return FShieldRailObstacle::MakeBox(
		ShieldRailSpurPrivate::GetPoint(Region, Region.SpurLength * 0.5), Region.YawDegrees,
		FVector2D(Region.SpurLength * 0.5 + 10.0, HalfWidth));
}

FVector2D ShieldRailSpur::GetSecondInnerEnd(const FShieldRailRegion& Region)
{
	return Region.Centre + Region.SecondSpur.InnerEnd.GetRotated(Region.YawDegrees);
}

TArray<FShieldRailObstacle> ShieldRailSpur::GetAllKeptFree(const FShieldRailRegion& Region)
{
	TArray<FShieldRailObstacle> KeptFree;
	if (Region.GetHasSpur())
	{
		KeptFree.Add(GetKeptFree(Region));
	}
	if (Region.GetHasSecondSpur())
	{
		const FShieldRailSecondSpur& Second = Region.SecondSpur;
		const FVector2D Middle =
			Second.InnerEnd + FVector2D(Second.Length * 0.5, 0.0).GetRotated(Second.YawDegrees);
		KeptFree.Add(FShieldRailObstacle::MakeBox(
			Region.Centre + Middle.GetRotated(Region.YawDegrees), Region.YawDegrees + Second.YawDegrees,
			FVector2D(Second.Length * 0.5 + 10.0, HalfWidth)));
	}
	return KeptFree;
}

const FShieldRailTrack* ShieldRailSpur::Find(const FShieldRailNetwork& Network, const FShieldRailRegion& Region)
{
	return Region.GetHasSpur() ? ShieldRailSpurPrivate::FindFrom(Network, GetInnerEnd(Region)) : nullptr;
}

const FShieldRailTrack* ShieldRailSpur::FindSecond(const FShieldRailNetwork& Network, const FShieldRailRegion& Region)
{
	return Region.GetHasSecondSpur() ? ShieldRailSpurPrivate::FindFrom(Network, GetSecondInnerEnd(Region)) : nullptr;
}

bool ShieldRailSpur::GetCanBeReached(const FShieldRailNetwork& Network, const FShieldRailRegion& Region)
{
	TArray<FVector2D> Places;
	if (Region.GetHasSpur())
	{
		Places.Add(GetCarPlace(Region));
	}
	// The second one is laid only where the loop is near enough.
	if (FindSecond(Network, Region) != nullptr)
	{
		const FVector2D Outward = FVector2D(1.0, 0.0).GetRotated(Region.YawDegrees + Region.SecondSpur.YawDegrees);
		Places.Add(GetSecondInnerEnd(Region) + Outward * (Region.SecondSpur.Length - CarPlace));
	}
	// The track has to lead to the place itself, not only near it.
	constexpr double SamePlace = 60.0;
	const FShieldRailSpot Hall = ShieldRailExit::FindCarSpot(Network);
	return not Hall.GetIsValid() || not Places.ContainsByPredicate([&Network, &Hall](const FVector2D& Place)
	{
		const FShieldRailSpot Spot = ShieldRailTravel::FindNearestSpot(Network, Place);
		FShieldRailWay Way;
		return not Spot.GetIsValid() ||
			FVector2D::Distance(FVector2D(ShieldRailTravel::GetLocation(Network, Spot)), Place) > SamePlace ||
			not ShieldRailTravel::FindRoute(Network, Hall, Spot, Way);
	});
}

void ShieldRailSpur::RemoveLoose(const TArray<FShieldRailRegion>& Regions, FShieldRailNetwork& InOutNetwork)
{
	TArray<int32> LooseIds;
	for (const FShieldRailTrack& Track : InOutNetwork.GetTracks())
	{
		const bool bHasRegion = Regions.ContainsByPredicate([&InOutNetwork, &Track](const FShieldRailRegion& Region)
		{
			return ShieldRailSpurPrivate::GetBelongsTo(InOutNetwork, Track, Region);
		});
		if (Track.Source == EShieldRailTrackSource::Spur &&
			(not bHasRegion || not ShieldRailBranches::GetIsStillJoined(InOutNetwork, Track)))
		{
			LooseIds.Add(Track.Id);
		}
	}
	for (const int32 TrackId : LooseIds)
	{
		InOutNetwork.RemoveTrack(TrackId);
	}
}

void ShieldRailSpur::LayToLoop(
	const FShieldRailRegion& Region, const FShieldRailTerrain& Terrain, FShieldRailNetwork& InOutNetwork)
{
	if (Region.GetHasSpur())
	{
		ShieldRailSpurPrivate::Lay(
			GetInnerEnd(Region), Region.YawDegrees + 180.0, Region.SpurLength, Terrain, InOutNetwork);
	}
	if (Region.GetHasSecondSpur())
	{
		ShieldRailSpurPrivate::Lay(GetSecondInnerEnd(Region), Region.YawDegrees + Region.SecondSpur.YawDegrees,
		                           Region.SecondSpur.Length, Terrain, InOutNetwork);
	}
}
