// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "ShieldRailTrainMotion.h"

/** Measurements of the roundhouse; keep them equal to _AssetSource/ShieldRail/build_roundhouse.py. The origin is the middle of the turntable. */
namespace ShieldRailRoundhouseKit
{
	constexpr int32 StallCount = 4;
	constexpr double FirstStallYaw = -90.0;
	constexpr double YawBetweenStalls = 45.0;
	// Where the stalls begin, with the doors just inside.
	constexpr double DoorRadius = 905.0;
	// Of the middle of a wagon in its stall.
	constexpr double StallRadius = 1390.0;
	// From here in, a wagon is clear of the door.
	constexpr double ClearOfDoorRadius = 430.0;
	constexpr double PlateTop = 12.0;
	constexpr int32 PanelsPerDoor = 6;
	constexpr double PanelHeight = 100.0;
	// An open door lies under the roof.
	constexpr double OpenDoorHeight = 630.0;
	constexpr double SpurInnerEnd = 620.0;

	constexpr double GetStallYaw(const int32 Stall)
	{
		return FirstStallYaw + Stall * YawBetweenStalls;
	}

	/** @return A panel of a door, relative to the building. @param Openness From 0, closed, to 1. */
	inline FTransform GetDoorPanel(const int32 Stall, const int32 Panel, const double Openness)
	{
		constexpr double TrackBeforeBend = OpenDoorHeight - PlateTop;
		constexpr double TrackLength = TrackBeforeBend + PanelHeight * 0.5;
		const double Along = Panel * PanelHeight + Openness * TrackLength;
		const double UnderRoof = FMath::Max(0.0, Along - TrackBeforeBend);
		// A panel tips over while it passes the bend of its track.
		const double Pitch = 90.0 * FMath::Clamp((Along + PanelHeight - TrackBeforeBend) / PanelHeight, 0.0, 1.0);
		const FVector InStall(DoorRadius + UnderRoof, 0.0, PlateTop + FMath::Min(Along, TrackBeforeBend));
		const FRotator StallRotation(0.0, GetStallYaw(Stall), 0.0);
		// Tips its top towards the back of the stall.
		return FTransform(StallRotation.Quaternion() * FRotator(-Pitch, 0.0, 0.0).Quaternion(),
		                  StallRotation.RotateVector(InStall));
	}

	/** @return A wagon at a distance from the middle of the turntable, relative to the building. @param Height Of the rails. */
	inline FShieldRailWagonSeat GetWagonSeat(
		const double TrackYaw, const double Radius, const double WagonYaw, const double Height = PlateTop)
	{
		const FVector Out = FRotator(0.0, TrackYaw, 0.0).Vector();
		const FVector Forward = FRotator(0.0, WagonYaw, 0.0).Vector();
		const FQuat Rotation = FRotator(0.0, WagonYaw, 0.0).Quaternion();
		const FVector Middle = Out * Radius + FVector(0.0, 0.0, Height);
		FShieldRailWagonSeat Seat;
		Seat.Body = FTransform(Rotation, Middle);
		Seat.Bogies[0] = FTransform(Rotation, Middle + Forward * ShieldRailTrainKit::BogieOffset);
		Seat.Bogies[1] = FTransform(Rotation, Middle - Forward * ShieldRailTrainKit::BogieOffset);
		return Seat;
	}
}
