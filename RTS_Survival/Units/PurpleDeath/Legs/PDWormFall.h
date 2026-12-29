// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "PDWormPose.h"

struct FPDGrabTarget;

/** The death of a worm: a chain of heavy links that writhes, loses its strength, falls and lies on the ground. */
class RTS_SURVIVAL_API FPDWormFall
{
public:
	/**
	 * @param Rig Skeleton.
	 * @param Pose How it is held at this moment.
	 * @param Before How it was held a frame ago.
	 * @param FrameSeconds Time between the two.
	 * @param GroundHeight Of the ground around it.
	 * @param Seed Chance.
	 */
	void Start(const FPDWormRig& Rig, const FPDWormPose& Pose, const TArray<FVector>& Before, double FrameSeconds,
		double GroundHeight, uint32 Seed);
	void SetGround(const int32 Joint, const double Height) { M_Links[Joint].Ground = Height; }
	/**
	 * @param Rig Skeleton.
	 * @param Vehicle What it lies on, or nothing.
	 * @param Hull Where that is.
	 * @param Seconds Time step.
	 */
	void Update(const FPDWormRig& Rig, const FPDGrabTarget* Vehicle, const FTransform& Hull, double Seconds);
	/** Puts the bones where the links are. */
	void Draw(FPDWormPose& Pose) const;

	bool GetHasStarted() const { return not M_Links.IsEmpty(); }
	bool GetIsLying() const { return M_StillSeconds > 0.3; }
	double GetSeconds() const { return M_Seconds; }

private:
	struct FLink
	{
		FVector Place = FVector::ZeroVector;
		FVector Last = FVector::ZeroVector;
		FVector Up = FVector::UpVector;
		double Ground = 0.0;
		double Radius = 0.0;
		// It was this deep in the ground when it died, and the ground does not spit it out.
		double Buried = 0.0;
		// Its share of the correction with a neighbour; 0 when the soil holds it.
		double Looseness = 1.0;
	};

	TArray<FLink> M_Links;
	TArray<double> M_Lengths;
	double M_Seconds = 0.0;
	double M_StillSeconds = 0.0;
	double M_Rest = 0.0;
	double M_Phase = 0.0;
	// The head keeps its angle to the neck.
	double M_HeadLength = 0.0;

	void Step();
	void KeepShape(const FPDWormRig& Rig);
	void KeepOut(const FPDGrabTarget* Vehicle, const FTransform& Hull);
	/** Spreads the twist of the skin evenly along the body. */
	void Untwist();
	static void Pull(FLink& First, FLink& Second, double Wanted);
};
