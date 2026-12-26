// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailStorageLayout.h"

namespace ShieldRailStorageLayoutPrivate
{
	// Harvesters line up beyond the loop (its middle is at 2450) and reverse over it.
	constexpr float ApproachDistance = 1700.f;
	// The drop height is measured from here: a grab opens over the walls of the store.
	constexpr double BinHeight = 60.0;
	// The same as the bays of the other nomadic buildings (NomadicVehicleNavFootprint.cpp).
	constexpr double LaneBehindPick = 300.0;
	constexpr double LaneBeyondApproach = 600.0;
	constexpr float LaneHalfWidth = 330.f;

	FUnloadBaySettings MakeBay(const double AlongSide, const EUnloadTrolleyRunDirection RunDirection)
	{
		constexpr double PickForward = 1500.0;
		FUnloadBaySettings Bay;
		Bay.PickPoint = FVector(PickForward, AlongSide, 0.0);
		Bay.DockYaw = 0.f;
		Bay.ApproachDistance = ApproachDistance;
		Bay.RunDirection = RunDirection;
		return Bay;
	}
}

const TArray<ShieldRailStorageLayout::FStore>& ShieldRailStorageLayout::GetStores()
{
	static const TArray<FStore> Stores = {
		{ERTSResourceType::Resource_VehicleParts, 970.0, 1270.0},
		{ERTSResourceType::Resource_Radixite, 1270.0, 1610.0},
		{ERTSResourceType::Resource_Metal, 1610.0, 1950.0}
	};
	return Stores;
}

const ShieldRailStorageLayout::FStore* ShieldRailStorageLayout::FindStore(const ERTSResourceType Resource)
{
	return GetStores().FindByPredicate([Resource](const FStore& Store) { return Store.Resource == Resource; });
}

TArray<FVector> ShieldRailStorageLayout::GetRail()
{
	// From the back of the metal store over the radixite store to the inner bay, past the bows of both harvesters to the
	// outer bay, and over the metal store to the radixite store. Each trolley keeps to its own leg.
	return {
		FVector(750.0, 1860.0, 0.0), FVector(750.0, 1700.0, 0.0), FVector(750.0, 1520.0, 0.0),
		FVector(790.0, 1400.0, 0.0), FVector(900.0, 1330.0, 0.0), FVector(1080.0, 1270.0, 0.0),
		FVector(1280.0, 1235.0, 0.0), FVector(1500.0, 1240.0, 0.0), FVector(1610.0, 1360.0, 0.0),
		FVector(1630.0, 1500.0, 0.0), FVector(1610.0, 1640.0, 0.0), FVector(1500.0, 1760.0, 0.0),
		FVector(1250.0, 1800.0, 0.0), FVector(1050.0, 1790.0, 0.0), FVector(950.0, 1700.0, 0.0),
		FVector(930.0, 1580.0, 0.0), FVector(930.0, 1480.0, 0.0)
	};
}

TArray<FUnloadBaySettings> ShieldRailStorageLayout::GetBays()
{
	using ShieldRailStorageLayoutPrivate::MakeBay;
	return {
		MakeBay(1240.0, EUnloadTrolleyRunDirection::AgainstRail),
		MakeBay(1760.0, EUnloadTrolleyRunDirection::AlongRail)
	};
}

TArray<FUnloadBinSettings> ShieldRailStorageLayout::GetBins()
{
	TArray<FUnloadBinSettings> Bins;
	for (const FStore& Store : GetStores())
	{
		if (Store.Resource == ERTSResourceType::Resource_VehicleParts)
		{
			continue;
		}
		FUnloadBinSettings& Bin = Bins.AddDefaulted_GetRef();
		Bin.Resource = Store.Resource;
		Bin.FallbackLocation = Store.GetMiddle();
		Bin.FallbackLocation.Z = ShieldRailStorageLayoutPrivate::BinHeight;
	}
	return Bins;
}

FVector ShieldRailStorageLayout::GetWaitingPoint()
{
	return FVector(3300.0, 250.0, 0.0);
}

TArray<FRTSNavKeepClearLane> ShieldRailStorageLayout::GetBayLanes(const FTransform& Building)
{
	using namespace ShieldRailStorageLayoutPrivate;
	const FTransform Frame(Building.GetRotation(), Building.GetLocation());
	TArray<FRTSNavKeepClearLane> Lanes;
	for (const FUnloadBaySettings& Bay : GetBays())
	{
		const FVector Ahead = FRotator(0.f, Bay.DockYaw, 0.f).Vector();
		FRTSNavKeepClearLane& Lane = Lanes.AddDefaulted_GetRef();
		Lane.Start = FVector2D(Frame.TransformPosition(Bay.PickPoint - Ahead * LaneBehindPick));
		Lane.End = FVector2D(Frame.TransformPosition(Bay.PickPoint + Ahead * (Bay.ApproachDistance + LaneBeyondApproach)));
		Lane.HalfWidth = LaneHalfWidth;
	}
	return Lanes;
}
