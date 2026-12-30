// Copyright (C) Bas Blokzijl - All rights reserved.
// Every balance number of Sinkhole. First values, not looked at by the owner yet (the 5 s are the owner's).

#pragma once

#include "CoreMinimal.h"

namespace PDAbilitySinkholeNumbers
{
	// As Undermine. Counted again from the moment the vehicle is seized.
	constexpr int32 CooldownSeconds = 45;
	// The vehicle cannot move for this long, with the way down and up inside it.
	constexpr float StuckSeconds = 5.f;
	constexpr float SinkSeconds = 0.8f;
	constexpr float RiseSeconds = 0.8f;
	// The Reclaimer gives up when it has not reached the vehicle by then.
	constexpr float MaxTravelSeconds = 30.f;

	// Of the whole height, turret included.
	constexpr float SinkShare = 0.5f;
	// Of the hull without turret: the deck and what stands on it stay out, so that turrets can still fire.
	constexpr float MostHullShare = 0.9f;
	constexpr float LeastDepthCm = 50.f;
	// It lists towards the Reclaimer.
	constexpr float LeanDegrees = 6.f;
	// A vehicle whose origin is this far above the landscape stands on a bridge or a building.
	constexpr float OnStructureCm = 200.f;
	// Where the mouth takes hold, as a share of the hull's height.
	constexpr float MouthHeightShare = 0.7f;
}
