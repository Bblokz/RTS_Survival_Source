// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * Where everything of the sunken magazine is, in centimetres in the axes of the building: the origin is the middle of the plate
 * in X, the line of the track in Y and the ground in Z. The same numbers are in _AssetSource/ShieldRail/Magazine/build_magazine.py:
 * change both. Nothing goes below the top of the plate, because the landscape lies there: what sinks fits in the hollow bunker.
 */
namespace ShieldRailMagazineLayout
{
	constexpr int32 KindCount = 3;
	constexpr int32 TraysPerLift = 2;
	constexpr int32 TraysPerCart = 4;

	// The origin of a building lies this far under the top of its plate, see AShieldRailBase::PlanBuilding.
	constexpr double PlateTop = 12.0;
	constexpr double RoofHeight = 330.0;

	// The dead end: from the edge of the plate to the buffer stop, and to the middle of the cart.
	constexpr double SpurLength = 1540.0;
	constexpr double CartPlaceFromEdge = 960.0;
	constexpr double CartX = -690.0;
	// The trays on the deck, from the middle of the cart along the track.
	constexpr double Rows[TraysPerCart] = {-349.5, -116.5, 116.5, 349.5};
	// From where the cart stands on the plate to where its trays lie.
	constexpr double DeckHeight = 142.0;

	// The shafts of the three lifts.
	constexpr double WellX[KindCount] = {-1110.0, -550.0, 10.0};
	constexpr double WellY = -1245.0;
	constexpr double WellHalfX = 128.0;
	constexpr double WellHalfY = 360.0;
	// The two trays on a lift.
	constexpr double TrayY[TraysPerLift] = {-1065.0, -1425.0};
	constexpr double TrayHalfX = 116.0;
	constexpr double TrayHalfY = 166.0;
	constexpr double TrayHeight = 88.0;
	constexpr double LiftLow = 30.0;
	constexpr double LiftHigh = 335.0;

	// The pit of the crane.
	const FVector2D PitMin(-650.0, -780.0);
	const FVector2D PitMax(530.0, -610.0);

	// The leaves of the hatches slide under the roof.
	constexpr double LeafBottom = 297.0;
	constexpr double WellLeafTravel = 128.0;
	constexpr double PitLeafTravel = 85.0;

	const FVector2D Mast(-550.0, -695.0);
	constexpr double MastFoot = 18.0;
	// Each of the two moving tubes goes up by this.
	constexpr double MastStep = 195.0;
	// The underside of the jib when it lies in its pit.
	constexpr double JibLow = 245.0;
	constexpr double JibThickness = 41.0;
	constexpr double JibLength = 1014.0;
	constexpr double JibTail = 90.0;
	constexpr double JibHalfWidth = 40.0;
	constexpr double TrolleyHalf = 42.0;
	// The beam that takes the trays hangs this far under the jib on its way.
	constexpr double HookBelowJib = 85.0;
	constexpr double SpreaderHalfLength = 168.0;
	constexpr double SpreaderHalfWidth = 65.0;
	// Its hooks go down to the handles of a tray.
	constexpr double SpreaderDepth = 64.0;
	constexpr double SpreaderHeight = 40.0;
	// From the bottom of a tray to the beam that holds it.
	constexpr double HookAboveTray = 112.0;

	// How the crane lies in its pit.
	constexpr double StowedReach = 300.0;
	constexpr double StowedTurn = 90.0;
}
