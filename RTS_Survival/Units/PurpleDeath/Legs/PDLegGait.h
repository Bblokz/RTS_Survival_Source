// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

struct FPDLegRig;
struct FPDLegsTuning;

/** Small generator of its own, so a creature's variation is the same in every run with the same seed. */
struct FPDLegsRandom
{
	uint32 State = 1;

	explicit FPDLegsRandom(const uint32 Seed = 1) : State(Seed * 2654435761u + 1u)
	{
	}

	/** @return Evenly spread from 0 to 1. */
	double Get01();
	double GetBetween(double Low, double High) { return Low + (High - Low) * Get01(); }
	/** @return Evenly spread from -1 to 1. */
	double GetSigned() { return GetBetween(-1.0, 1.0); }
};

/** Moves a value like a weight on a spring, so that nothing in the body starts or stops at once. */
struct RTS_SURVIVAL_API FPDSpring
{
	FVector Value = FVector::ZeroVector;
	FVector Speed = FVector::ZeroVector;

	/**
	 * @brief Exact step of a damped spring, stable at any frame time.
	 * @param Target Where the value wants to go.
	 * @param Frequency Swings per second without damping.
	 * @param Damping 1 comes to rest without a swing; less swings past the target.
	 * @param Seconds Time step.
	 */
	void Update(const FVector& Target, double Frequency, double Damping, double Seconds);
	void Snap(const FVector& Target);
};

/** Step length and timing at one speed. */
struct FPDGaitTiming
{
	// From one lift of a claw to its next.
	double CycleSeconds = 1.0;
	double SwingSeconds = 0.3;
	double StanceSeconds = 0.7;
};

/**
 * Which claws go together, and how long and how quick the steps are. Slow creatures move few legs at a time; the steps
 * get longer and quicker with speed as those of real animals do.
 */
struct RTS_SURVIVAL_API FPDLegGait
{
	/**
	 * @param Rig The legs, in the order around the body.
	 * @param InLegLength Length of the longest leg in the world, in cm.
	 * @param Tuning Stride and variation.
	 * @param Random Gives this creature its own cadence.
	 */
	void Init(const FPDLegRig& Rig, double InLegLength, const FPDLegsTuning& Tuning, FPDLegsRandom& Random);

	FPDGaitTiming GetTiming(double Speed) const;

	/** @return Place of the leg in the cycle, from 0 to 1, at this speed. */
	double GetPhase(int32 Leg, double Speed) const;

	int32 GetMostInAir() const { return M_NumLegs / 2; }
	/** @return Speed in cm/s at which the creature runs rather than walks. */
	double GetRunSpeed() const { return M_RunSpeed; }
	/** @return Furthest a claw may stand ahead of or behind its natural place while walking, in cm. */
	double GetLongestHalfStride() const { return M_LongestHalfStride; }
	double GetSettleSeconds() const { return M_LongestSwing * 0.8; }

private:
	int32 M_NumLegs = 0;
	double M_LegLength = 100.0;
	double M_StrideScale = 1.0;
	double M_LongestHalfStride = 25.0;
	double M_RunSpeed = 100.0;
	double M_LongestSwing = 0.3;
	TArray<double> M_Stagger;

	/** @return Furthest that every leg can stand from its natural place, as a share of the longest leg. */
	static double GetHalfStrideInReach(const FPDLegRig& Rig);
	double GetSwingShare(double Speed) const;
	bool GetGoesOneByOne(double Speed) const;
};
