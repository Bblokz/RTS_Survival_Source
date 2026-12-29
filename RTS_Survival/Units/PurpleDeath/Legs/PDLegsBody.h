// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "PDLegGait.h"

struct FPDLegRig;
struct FPDLegsTuning;

/** The moved body: a turn about the middle of the hips and an offset, in the component space of the mesh. */
struct FPDBodyPose
{
	FVector Pivot = FVector::ZeroVector;
	FVector Offset = FVector::ZeroVector;
	FQuat Rotation = FQuat::Identity;

	/** From the space of the resting body to component space, and back. */
	FVector ToComponent(const FVector& RestPoint) const { return Pivot + Offset + Rotation.RotateVector(RestPoint - Pivot); }
	FVector ToRest(const FVector& Point) const { return Pivot + Rotation.UnrotateVector(Point - Pivot - Offset); }
};

/** What the body needs to know about one claw, in component space. */
struct FPDBodySupport
{
	// Where it stands or is about to land, and where the claw itself is now.
	FVector Foothold = FVector::ZeroVector;
	FVector Claw = FVector::ZeroVector;
	FVector Home = FVector::ZeroVector;
	bool bCarries = true;
	// 1 holds the body within reach of HeldAt; less leaves some slack, 0 is a claw in the air.
	double Hold = 1.0;
	FVector HeldAt = FVector::ZeroVector;
};

/** What the creature is up to this frame; distances in component space. */
struct FPDBodyWish
{
	FVector Acceleration = FVector::ZeroVector;
	FVector Velocity = FVector::ZeroVector;
	double YawRate = 0.0;
	// The creature was lifted or dropped by this in one go; the body follows smoothly.
	double VerticalStep = 0.0;
	// 0 standing, 1 running.
	double Run = 0.0;
	double StandingSeconds = 0.0;
	double Brace = 0.0;
	// Weight of what it carries high on its back, from 0 to 1.
	double Load = 0.0;
	// How far a throw presses it down; below 0 it comes up after the shot.
	double Press = 0.0;
	bool bIsStill = false;
	bool bHasLife = true;
	// Lunge: direction seen from above, and how far through it is (negative = none).
	FVector LungeDirection = FVector::ForwardVector;
	double LungeShare = -1.0;
	bool bHasLegs = true;
	double DeadSeconds = -1.0;
	double Sink = 0.0;
};

/** Carries the body on the claws: height, slope, sway, lean, breathing, lunge, recoil, and the death of a creature without legs. */
class RTS_SURVIVAL_API FPDLegsBody
{
public:
	void Init(const FPDLegRig& Rig, const FPDLegsTuning& Tuning, FPDLegsRandom& Random, double WorldScale);

	/**
	 * @brief Works the body's place out from the claws and what the creature is doing.
	 * @param Rig Hips and reach of the legs.
	 * @param Tuning Values from the mesh.
	 * @param Supports One per leg, in the order of the rig.
	 * @param Wish Movement and actions.
	 * @param Seconds Time step; zero sets the body down at once.
	 */
	void Update(const FPDLegRig& Rig, const FPDLegsTuning& Tuning, TConstArrayView<FPDBodySupport> Supports,
		const FPDBodyWish& Wish, double Seconds);

	/** @param Share Part of a full group of legs that landed; the body gives under it. */
	void Land(double Share);
	/** @param Direction May also point down, for a shot that goes up. */
	void Recoil(const FVector& Direction, double Travel);
	const FPDBodyPose& GetPose() const { return M_Pose; }
	/** @return How fast the body moves over its claws. */
	FVector GetSpeed() const { return M_Place.Speed + M_Kick.Speed; }
	/** @return Ground under the claws: a point below the hips, and its direction up. */
	FVector GetGroundPoint() const { return FVector(M_Pose.Pivot.X, M_Pose.Pivot.Y, M_Ground.Height); }
	FVector GetGroundNormal() const { return FVector(-M_Ground.SlopeX, -M_Ground.SlopeY, 1.0).GetSafeNormal(); }

private:
	/** Ground under the claws as a plane: height in the middle and slopes along X and Y. */
	struct FGround
	{
		double Height = 0.0;
		double SlopeX = 0.0;
		double SlopeY = 0.0;
	};

	FPDBodyPose M_Pose;
	FGround M_Ground;
	FPDSpring M_Place;
	// Roll, pitch and yaw in radians, as a turn vector.
	FPDSpring M_Turn;
	FPDSpring M_Kick;
	// A high load swings after the body, as a turn vector.
	FPDSpring M_LoadSwing;
	FPDLegsRandom M_Random;
	double M_Size = 100.0;
	double M_Frequency = 3.0;
	double M_LandingSpeed = 0.0;
	double M_Clock = 0.0;
	// Place in the crawling wave of a creature without legs, in radians.
	double M_CrawlPhase = 0.0;
	double M_NextShiftSeconds = 0.0;
	FVector M_WeightShift = FVector::ZeroVector;
	FVector M_EasedShift = FVector::ZeroVector;
	// Pull of stretched legs on the body; eases off when they let go.
	FVector M_Pull = FVector::ZeroVector;
	// How a dead creature without legs lies: roll and pitch in radians.
	FVector M_DeathTurn = FVector::ZeroVector;

	FGround FitGround(TConstArrayView<FPDBodySupport> Supports) const;
	FVector GetWantedPlace(const FPDLegsTuning& Tuning, TConstArrayView<FPDBodySupport> Supports, const FGround& Ground,
		const FPDBodyWish& Wish) const;
	FVector GetWantedTurn(const FPDLegsTuning& Tuning, TConstArrayView<FPDBodySupport> Supports, const FGround& Ground,
		const FPDBodyWish& Wish) const;
	/** @return How much more the right legs carry than the left ones, scaled by the tuned sway. */
	static double GetCarryingSide(const FPDLegsTuning& Tuning, TConstArrayView<FPDBodySupport> Supports,
		const FPDBodyWish& Wish);
	/** A body without legs works itself forward: a wave runs through it, quicker with speed. */
	void AddCrawl(const FPDBodyWish& Wish, double Seconds, FVector& InOutOffset, FVector& InOutTurn);
	/** @return Breathing from -1 to 1, deeper and shallower in turns. */
	double GetBreath(double PhaseLag) const;
	void UpdateIdleLife(const FPDLegsTuning& Tuning, const FPDBodyWish& Wish, double Seconds);
	void UpdateLoad(const FPDBodyWish& Wish, double Seconds);
	void AddLunge(const FPDLegsTuning& Tuning, const FPDBodyWish& Wish, FVector& InOutOffset, FVector& InOutTurn) const;
	/** Without legs: rears up once more, slams down on its belly and heels over a little. */
	void AddDeath(const FPDLegsTuning& Tuning, const FPDBodyWish& Wish, FVector& InOutOffset, FVector& InOutTurn) const;
	void KeepLegsInReach(const FPDLegRig& Rig, TConstArrayView<FPDBodySupport> Supports, double Seconds);
};
