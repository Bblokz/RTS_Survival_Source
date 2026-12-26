// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

enum class EShieldRailGrabEvent : uint8
{
	None,
	// The jaws are shut round the load: it is taken now.
	Bite,
	// The jaws are open again: the load falls.
	Release
};

/** @brief Where a grab hangs, in the axes of what it belongs to. */
struct FShieldRailGrabPose
{
	// Of the portal along its track.
	double Along = 0.0;
	// Of the trolley on the portal.
	double Across = 0.0;
	// Of the top of the grab's head.
	double Height = 0.0;
	// From shut to open.
	double Jaw = 0.0;
};

/** @brief How fast each part moves, per second. */
struct FShieldRailGrabSpeeds
{
	double Along = 250.0;
	double Across = 300.0;
	double Height = 250.0;
	double Jaw = 2.5;
};

/** @brief One thing the crane does. Parts without a target stay where they are; all others move at the same time. */
struct FShieldRailGrabStep
{
	TOptional<double> Along;
	TOptional<double> Across;
	TOptional<double> Height;
	TOptional<double> Jaw;
	// Comes when every part has arrived.
	EShieldRailGrabEvent Event = EShieldRailGrabEvent::None;
};

/** @brief Where a grab picks a load up and where it lets go of it. */
struct FShieldRailGrabJob
{
	double PickAlong = 0.0;
	double PickAcross = 0.0;
	double PickHeight = 0.0;
	double DropAlong = 0.0;
	double DropAcross = 0.0;
	double DropHeight = 0.0;
	// High enough to pass over everything in between.
	double TravelHeight = 0.0;
};

/** @brief A crane with a grab, as plain data: a list of steps that it works through. The cart and the crane yard use it. */
class FShieldRailGrab
{
public:
	FShieldRailGrabSpeeds Speeds;

	const FShieldRailGrabPose& GetPose() const { return M_Pose; }
	void SetPose(const FShieldRailGrabPose& Pose);
	bool GetIsIdle() const { return M_Steps.IsEmpty(); }
	bool GetIsCarrying() const { return bM_IsCarrying; }
	/** Between the bite and letting go; set by whoever knows whether there was something to bite in. */
	void SetIsCarrying(const bool bIsCarrying) { bM_IsCarrying = bIsCarrying; }
	void StartJob(const FShieldRailGrabJob& Job);
	/** Lets go of nothing, goes up and to a place. Whatever it was doing ends. */
	void GoTo(double Along, double Across, double TravelHeight);
	/** @return What happened in this time, at most one event. */
	EShieldRailGrabEvent Tick(double Seconds);

private:
	FShieldRailGrabPose M_Pose;
	TArray<FShieldRailGrabStep> M_Steps;
	bool bM_IsCarrying = false;
};
