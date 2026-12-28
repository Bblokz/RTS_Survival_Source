// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

/** The parts that keep a vehicle from making small needless turns. Each can be switched off with RTS.SmoothDriving. */
enum class ETrackSmoothing : int32
{
	// A pivot at the goal goes on until the nose really points at it, instead of driving off past it.
	AlignAtGoal = 1 << 0,
	// The hull stops turning in time instead of swinging past the direction it wants.
	EaseSteering = 1 << 1,
	// The side to pass on is chosen once per frame, for the nearest vehicle.
	OnePassingSide = 1 << 2,
	// A side kept from before no longer pulls the vehicle towards the one it wants to pass.
	NoPullTowardsOthers = 1 << 3,
	// After passing, the vehicle returns to its path gradually.
	GradualReturn = 1 << 4,
	// Making room does not by itself put a vehicle into reverse.
	NoReverseFromAvoidance = 1 << 5,
	// While an idle ally makes room the hull stands still instead of repeating its last turn.
	StandStillWhileWaiting = 1 << 6,
	// A vehicle that starts beside a wall turns on the spot before it drives off.
	AlignBesideWall = 1 << 7,
	// Paths keep the hull's corner clear of building corners. Off by default: tanks brush a bunker with it, and crowds gain nothing.
	RoomToTurn = 1 << 8
};

namespace TrackSmoothDriving
{
	bool GetIsOn(ETrackSmoothing Part);
}
