// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * Sizes of the roll-over rings, in the axes of the bay: the origin is the middle of its place on the plate, X the open side.
 * The same numbers as in _AssetSource/ShieldRail/RepairBay/build_repair_bay.py. Centimetres and degrees.
 */
namespace ShieldRailRepairLayout
{
	// The rings turn round this height.
	constexpr double Axis = 330.0;
	constexpr double RingInside = 350.0;
	constexpr double RingOutside = 385.0;
	constexpr double RingX[] = {-275.0, 225.0};
	// The tracks of a vehicle in the rings stand on this height.
	constexpr double Deck = 75.0;
	// The ramp: its high end meets the cradle, its low end lies on the plate.
	constexpr double RampTop = 290.0;
	constexpr double RampFoot = 530.0;
	// Edge of the plate; beyond it is ground, and the loop track.
	constexpr double PlateEdge = 620.0;
	constexpr double PlateHeight = 12.0;
	// Nothing may stop between the plate and here, because of the trains.
	constexpr double TrackEnd = 1410.0;

	// The hull of a vehicle has to stay between these, seen from the side; the way out lies at the front.
	constexpr double HullBack = -535.0;
	constexpr double HullFront = 290.0;
	constexpr double HullMiddle = -45.0;
	constexpr double WidestHull = 456.0;
	constexpr double HighestHull = 425.0;

	constexpr double ClampX[] = {-205.0, -25.0, 155.0};
	constexpr double ClampRest = 232.0;
	constexpr double RollerY = 362.0;
	constexpr double RollerZ = 104.0;
	constexpr double RollerRadius = 30.0;

	constexpr double StandX = -35.0;
	constexpr double StandRest = 490.0;
	constexpr double StandNearest = 205.0;
	constexpr double CreeperX = 105.0;
	constexpr double CreeperRest = -455.0;
	constexpr double CreeperWork = -300.0;
	const FVector Beacons[] = {FVector(520.0, -275.0, 100.0), FVector(520.0, 275.0, 100.0)};

	// The top of the vehicle leans towards the work stand (+Y).
	constexpr double RollDegrees = 48.0;
}
