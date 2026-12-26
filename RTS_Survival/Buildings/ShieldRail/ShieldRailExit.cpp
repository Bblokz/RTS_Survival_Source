// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailExit.h"

#include "UObject/Class.h"

#include "ShieldRailBranch.h"
#include "ShieldRailNetwork.h"

DEFINE_LOG_CATEGORY_STATIC(LogShieldRailExit, Log, All);

namespace ShieldRailExitPrivate
{
	// From the middle of the platform; further out than this the loop does not run past the door.
	constexpr double FurthestJoin = 3600.0;
	// A smaller platform has no room for the hall.
	constexpr double SmallestHalfExtent = 1900.0;

	EShieldRailRefusal Lay(const FShieldRailRegion& HQ, const FShieldRailTerrain& Terrain, FShieldRailNetwork& InOutNetwork)
	{
		FShieldRailBranch Branch;
		Branch.InnerEnd = HQ.Centre + FVector2D(ShieldRailExit::InnerEnd, 0.0).GetRotated(HQ.YawDegrees);
		Branch.YawDegrees = HQ.YawDegrees;
		Branch.LengthOnPlatform = HQ.HalfExtent.X - ShieldRailExit::InnerEnd;
		Branch.SlabLength = ShieldRailExit::FloorEnd - ShieldRailExit::InnerEnd;
		Branch.LargestReach = FurthestJoin - HQ.HalfExtent.X;
		Branch.Source = EShieldRailTrackSource::Exit;
		return ShieldRailBranches::Lay(Branch, Terrain, InOutNetwork);
	}
}

const FShieldRailTrack* ShieldRailExit::Find(const FShieldRailNetwork& Network)
{
	return Network.GetTracks().FindByPredicate([](const FShieldRailTrack& Track)
	{
		return Track.Source == EShieldRailTrackSource::Exit;
	});
}

bool ShieldRailExit::GetIsBlockedBy(const FShieldRailRegion& HQ, const FShieldRailRegion& Region)
{
	// The exit, the bends on both sides of it and the loop past them; on the side of the stores also the way of the
	// harvesters that wait and turn there.
	constexpr double Depth = 1700.0;
	constexpr double AcrossWorkshop = 1300.0;
	constexpr double AcrossStores = 2100.0;
	if (HQ.HalfExtent.GetMin() < ShieldRailExitPrivate::SmallestHalfExtent)
	{
		return false;
	}
	const FShieldRailObstacle Forecourt = FShieldRailObstacle::MakeBox(
		HQ.Centre + FVector2D(HQ.HalfExtent.X + Depth * 0.5, (AcrossStores - AcrossWorkshop) * 0.5).GetRotated(HQ.YawDegrees),
		HQ.YawDegrees, FVector2D(Depth * 0.5, (AcrossStores + AcrossWorkshop) * 0.5));
	return Region.GetOutline().GetDoesOverlap(Forecourt, 0.0);
}

void ShieldRailExit::Update(
	const FShieldRailRegion& HQ, const FShieldRailTerrain& Terrain, FShieldRailNetwork& InOutNetwork)
{
	if (HQ.HalfExtent.GetMin() < ShieldRailExitPrivate::SmallestHalfExtent)
	{
		return;
	}
	if (const FShieldRailTrack* Known = Find(InOutNetwork))
	{
		if (ShieldRailBranches::GetIsStillJoined(InOutNetwork, *Known))
		{
			return;
		}
		InOutNetwork.RemoveTrack(Known->Id);
	}
	const EShieldRailRefusal Refusal = ShieldRailExitPrivate::Lay(HQ, Terrain, InOutNetwork);
	UE_CLOG(Refusal != EShieldRailRefusal::None, LogShieldRailExit, Verbose, TEXT("SHIELD_RAIL_NO_EXIT reason=%s"),
	        *StaticEnum<EShieldRailRefusal>()->GetNameStringByValue(static_cast<int64>(Refusal)));
}

FShieldRailSpot ShieldRailExit::FindCarSpot(const FShieldRailNetwork& Network)
{
	const FShieldRailTrack* Track = Find(Network);
	if (Track == nullptr || not Track->bIsBuilt || not Track->CutSections.IsEmpty())
	{
		return {};
	}
	constexpr double Distance = CarPlace - InnerEnd;
	const FShieldRailStretch* Stretch = Network.FindStretchOnTrack(Track->Id, Distance);
	return Stretch == nullptr ? FShieldRailSpot() : FShieldRailSpot{Stretch->Id, Distance - Stretch->TrackStart};
}

bool ShieldRailExit::GetIsInHall(const FShieldRailRegion& HQ, const FVector2D& Point)
{
	const FVector2D Local = (Point - HQ.Centre).GetRotated(-HQ.YawDegrees);
	return FMath::Abs(Local.Y) < HalfWidth && Local.X > InnerEnd - HalfWidth && Local.X < ClearOfDoor;
}
