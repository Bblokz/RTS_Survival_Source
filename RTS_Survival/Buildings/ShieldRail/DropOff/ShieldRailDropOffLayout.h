// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Buildings/ShieldRail/DropOff/ShieldRailGrab.h"

class FShieldRailNetwork;

/**
 * The sizes of the drop-off cart, in the axes of the car: +X along the track, on the ground. They are those of
 * _AssetSource/ShieldRailDropOff/build_dropoff.py; change both.
 */
namespace ShieldRailCartLayout
{
	inline constexpr double BinCentres[] = {-257.5, 147.5};
	constexpr double BinFloor = 135.0;
	// Of the pile between a full and an almost empty bin.
	constexpr double RadixiteDepth = 100.0;
	constexpr double MetalLayerHeight = 21.0;
	constexpr int32 MetalLayerCount = 6;
	// Harvesters stop with their hold here, on either side of the track.
	constexpr double PickAlong = -55.0;
	constexpr double PickAcross = 366.0;
	// The harvester drives in from this far behind.
	constexpr double ApproachDistance = 1000.0;
	constexpr double WaitingPlace = 1500.0;
	constexpr double BeamHeight = 440.0;
	constexpr double TrolleyHeight = 457.0;
	constexpr double TravelHeight = 398.0;
	// Of the grab's head above the hold, and when it lets go over a bin.
	constexpr double HeadAboveHold = 130.0;
	constexpr double DropHeight = 350.0;
	// The beams slide out less far than the trolley on them, and the weight goes the other way.
	constexpr double BeamShare = 0.62;
	constexpr double WeightShare = 0.4;
	constexpr double LampHeight = 232.0;
	constexpr double LampAcross = 161.0;
	constexpr double LampSpacing = 36.0;
	constexpr int32 LampCount = 4;
	constexpr double GrabScale = 1.6;
}

/** @brief Where a cart stands to be emptied by a crane yard. */
struct FShieldRailCartStop
{
	FVector Location = FVector::ZeroVector;
	// Of the track, in the axes of the yard.
	double Across = 0.0;
	// The track lies outside the plate, so the crane needs its long girder.
	bool bNeedsLongGirder = false;
};

/**
 * The crane yard, in the axes of its building: +X along the yard, the track runs on the -Y side and harvesters drive through on
 * the +Y side towards -X.
 */
namespace ShieldRailCraneYardLayout
{
	constexpr double Floor = 12.0;
	constexpr int32 BayCount = 4;
	inline constexpr double BayCentres[] = {-750.0, -250.0, 250.0, 750.0};
	constexpr double BayAcross = -260.0;
	// Of the pile between a full and an almost empty bay.
	constexpr double PileDepth = 215.0;
	// The hold of a harvester that stands under the crane.
	constexpr double HoldAcross = 281.0;
	constexpr double ApproachDistance = 1300.0;
	inline const FVector WaitingPlace(2000.0, 390.0, 0.0);
	constexpr double RailTop = 1084.0;
	// The portal stays between its buffers.
	constexpr double LargestAlong = 700.0;
	constexpr double SmallTravelHeight = 860.0;
	constexpr double SmallDropHeight = 470.0;
	constexpr double SmallHeadAboveHold = 165.0;
	constexpr double SmallGrabScale = 2.0;
	constexpr double BigTravelHeight = 830.0;
	constexpr double BigPickHeight = 450.0;
	constexpr double BigDropHeight = 570.0;
	// Where the big grab hangs before any track is there.
	constexpr double BigRestAcross = -1000.0;
	constexpr double LampHeight = 150.0;
	constexpr double LampAcross = 121.0;
	constexpr double LampSpacing = 36.0;
	constexpr int32 LampCount = 4;

	/** @return Which bay the next load falls into, with so much in store. */
	int32 GetBayToFill(int32 Stored, int32 BayCapacity);
	/** @return From empty to full; the bays fill one after the other. */
	double GetBayFill(int32 BayIndex, int32 Stored, int32 BayCapacity);
	/** @return Nothing without a straight piece of whole track that the crane can reach. */
	TOptional<FShieldRailCartStop> FindCartStop(const FShieldRailNetwork& Network, const FTransform& Yard);
}
