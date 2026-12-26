// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailPartsHoist.h"

#include "ShieldRailStorageLayout.h"

namespace ShieldRailPartsHoistPrivate
{
	constexpr int32 MostWaitingCrates = 3;
	// The crate passes over the walls of the store.
	constexpr double TravelDrop = 120.0;
	constexpr double PickDrop = 418.0;
	constexpr double StoreDrop = 250.0;
	constexpr double StoreAlongSide = 1120.0;
	constexpr double PadAlongSide = ShieldRailStorageLayout::PadAlongSide;
	constexpr double GrabSeconds = 3.7;
	constexpr double ReleaseSeconds = 9.1;

	struct FHoistKey
	{
		double Seconds;
		double AlongSide;
		double Drop;
	};

	constexpr FHoistKey Keys[] = {
		{0.0, StoreAlongSide, TravelDrop},
		{2.0, PadAlongSide, TravelDrop},
		{3.5, PadAlongSide, PickDrop},
		{3.9, PadAlongSide, PickDrop},
		{5.4, PadAlongSide, TravelDrop},
		{7.4, StoreAlongSide, TravelDrop},
		{8.9, StoreAlongSide, StoreDrop},
		{9.3, StoreAlongSide, StoreDrop},
		{10.8, StoreAlongSide, TravelDrop}
	};
	constexpr int32 KeyCount = UE_ARRAY_COUNT(Keys);
}

void FShieldRailPartsHoist::AddCrate()
{
	M_CrateCount = FMath::Min(M_CrateCount + 1, ShieldRailPartsHoistPrivate::MostWaitingCrates);
}

double FShieldRailPartsHoist::GetCycleSeconds()
{
	using namespace ShieldRailPartsHoistPrivate;
	return Keys[KeyCount - 1].Seconds;
}

void FShieldRailPartsHoist::Tick(const double Seconds)
{
	if (not GetIsBusy())
	{
		return;
	}
	M_CycleSeconds += Seconds;
	if (M_CycleSeconds < GetCycleSeconds())
	{
		return;
	}
	M_CycleSeconds = 0.0;
	--M_CrateCount;
}

FShieldRailPartsHoist::FPose FShieldRailPartsHoist::GetPose() const
{
	using namespace ShieldRailPartsHoistPrivate;
	int32 Next = 1;
	while (Next < KeyCount - 1 && Keys[Next].Seconds < M_CycleSeconds)
	{
		++Next;
	}
	const FHoistKey& From = Keys[Next - 1];
	const FHoistKey& To = Keys[Next];
	const double Alpha = FMath::SmoothStep(From.Seconds, To.Seconds, M_CycleSeconds);
	FPose Pose;
	Pose.AlongSide = FMath::Lerp(From.AlongSide, To.AlongSide, Alpha);
	Pose.Drop = FMath::Lerp(From.Drop, To.Drop, Alpha);
	Pose.bCarriesCrate = GetIsBusy() && M_CycleSeconds >= GrabSeconds && M_CycleSeconds < ReleaseSeconds;
	return Pose;
}

bool FShieldRailPartsHoist::GetIsCrateOnPad() const
{
	const bool bIsFirstTaken = M_CycleSeconds >= ShieldRailPartsHoistPrivate::GrabSeconds;
	return M_CrateCount > (bIsFirstTaken ? 1 : 0);
}
