// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "PDLegRig.h"
#include "PDLegsBody.h"

/** The ground under a dying creature, as a plane in component space. */
struct FPDGroundPlane
{
	FVector Point = FVector::ZeroVector;
	FVector Normal = FVector::UpVector;

	double GetHeight(const FVector& Place) const { return FVector::DotProduct(Place - Point, Normal); }
};

/** The creature at the moment it dies; everything in component space. */
struct FPDDeathStart
{
	FPDBodyPose Pose;
	FPDGroundPlane Ground;
	FVector Velocity = FVector::ZeroVector;
	// Where the last hit pushed it; zero when nobody knows.
	FVector Push = FVector::ZeroVector;
	// What the creature carries, in the space of the resting body. It falls to the side of it, not onto it.
	TArray<FPDHullBall> Load;
	double Gravity = 980.0;
	// Legs that hold on to nothing, one for each leg; empty when all of them stand.
	TArray<bool> IsLoose;
	// It dies on top of something, so there is no ground in reach for a step that catches it.
	bool bIsOnVehicle = false;
};

/** A box that a dead creature slides off, such as the hull of the vehicle that it sat on. In component space. */
struct FPDDeathObstacle
{
	FTransform Place = FTransform::Identity;
	FVector HalfSize = FVector::ZeroVector;
	FVector Velocity = FVector::ZeroVector;
};

/**
 * Lets a creature with legs topple. The legs hold the body up until they give way, first those on one side; from there
 * its weight does the rest: the body falls, strikes the ground with its real volume, rolls and comes to rest.
 */
class RTS_SURVIVAL_API FPDLegsDeath
{
public:
	/**
	 * @param Rig Legs and volume of the creature.
	 * @param Start How it stands and moves when it dies.
	 * @param Claws Where the claws stand, in component space.
	 * @param Random Decides the side it falls to, the order of the legs and the twitches.
	 */
	void Start(const FPDLegRig& Rig, const FPDDeathStart& Start, TConstArrayView<FVector> Claws, FPDLegsRandom& Random);

	/**
	 * @param Rig Legs and volume of the creature.
	 * @param Claws Where the claws took hold, in component space; legs that gave way no longer look at them.
	 * @param Seconds Time step.
	 */
	void Update(const FPDLegRig& Rig, TConstArrayView<FVector> Claws, double Seconds);

	/** The first one carries the claws that still hold on. Call it before every update. */
	void SetObstacles(TArray<FPDDeathObstacle> Obstacles) { M_Obstacles = MoveTemp(Obstacles); }

	/** Bends a leg: held to the ground, on its way to the curl, or curled up and lying on the ground. */
	void PoseLeg(const FPDLeg& RigLeg, int32 Leg, FPDLeg::FPose& OutPose) const;

	/** @param Sink Distance that the whole creature has sunk into the ground. */
	void SetSink(double Sink);

	const FPDBodyPose& GetPose() const { return M_Pose; }
	/** @return Turn vector of the head, which rolls over the ground when the body lies. */
	FVector GetHeadTurn() const;
	/** @return True once nothing moves any more. */
	bool GetIsStill() const;
	/** @return Height of its highest part above the ground. */
	double GetTop(const FPDLegRig& Rig) const;
	/** @return How far the body has turned over, in radians. */
	double GetRoll() const;

private:
	struct FDeadLeg
	{
		// The leg weakens from here on and is gone after YieldSeconds.
		double YieldsAt = 0.0;
		double YieldSeconds = 0.2;
		double FoldSeconds = 0.8;
		// Time since it let go; negative while it still holds on.
		double Folding = -1.0;
		FVector Claw = FVector::ZeroVector;
		// Where the claw ends up, in the space of the resting body.
		FVector Curl = FVector::ZeroVector;
		// The catching step of the last stagger; zero for legs that stay where they are.
		FVector Stagger = FVector::ZeroVector;
		double TwitchAt = 0.0;
		double TwitchSize = 0.0;
		// Height of the hip that the leg wants to keep.
		double HipHeight = 0.0;
		// How much of that it loses before it gives way.
		double Sag = 0.0;
		// How the leg was bent when it let go, seen from the resting body.
		FPDLeg::FPose LetGoPose;
		// The curl it set out for then.
		FPDLeg::FPose CurledPose;
		// Keeps the leg above the ground that it lies on.
		FQuat GroundTurn = FQuat::Identity;
	};

	TArray<FDeadLeg> M_Legs;
	TArray<FPDHullBall> M_Hull;
	// The ball of the hull that stands for the legs bunched up under a lying body, and how big it gets.
	int32 M_Bunch = 0;
	double M_BunchRadius = 0.0;
	FPDGroundPlane M_Ground;
	TArray<FPDDeathObstacle> M_Obstacles;
	FPDBodyPose M_Pose;
	FVector M_FallDirection = FVector::ForwardVector;
	// Middle of the weight: at rest, now, and how it moves.
	FVector M_RestCentre = FVector::ZeroVector;
	FVector M_Centre = FVector::ZeroVector;
	FVector M_Velocity = FVector::ZeroVector;
	FVector M_Spin = FVector::ZeroVector;
	FQuat M_Rotation = FQuat::Identity;
	// Per unit of mass, about the axes of the resting body.
	FVector M_InverseInertia = FVector::OneVector;
	double M_Gravity = 980.0;
	// Big creatures die slower: all times of the death are shares of this.
	double M_Tempo = 1.0;
	double M_Seconds = 0.0;
	double M_Sink = 0.0;
	double M_HeadLoll = 0.0;
	bool bM_IsLying = false;
	// Part of it still lies on a vehicle: it slides on and does not come to rest, but not forever.
	bool bM_HangsOnVehicle = false;
	bool bM_StandsOnHead = false;
	double M_HungSeconds = 0.0;

	/** @return Radius of the part of the body between the hips. */
	static double GetTrunkRadius(const FPDLegRig& Rig);
	void Weigh(const FVector& HipCentre);
	void ChooseSide(const FPDLegRig& Rig, const FPDDeathStart& Start, TConstArrayView<FVector> Claws, FPDLegsRandom& Random);
	void PrepareLeg(const FPDLeg& RigLeg, FDeadLeg& Leg, const FVector& Claw, const FVector& HipCentre, FPDLegsRandom& Random);
	void Stagger(TConstArrayView<FVector> Claws, double LegLength);

	void Simulate(const FPDLegRig& Rig, double Seconds);
	/** @return 1 while the leg carries, 0 once it has given way. */
	double GetStrength(const FDeadLeg& Leg) const;
	void PushWithLeg(const FPDLeg& RigLeg, const FDeadLeg& Leg, double Seconds);
	void HitGround(double Seconds);
	void HitGroundWith(const FPDHullBall& Ball, double Seconds);
	/** A vehicle takes the body along a little, and lets it slide off to its nearer side, so that it never stays on top. */
	void HitObstacle(const FPDDeathObstacle& Obstacle, const FPDHullBall& Ball, double Seconds);
	/** A body that came down on its head tips over until it lies. @return Whether it still stands like that. */
	bool TipOver(const FPDLegRig& Rig, double Seconds);
	void PushAt(const FVector& Arm, const FVector& Impulse);
	/** @return Mass that a push at this place against the direction feels, per unit of mass. */
	double GetFeltMass(const FVector& Arm, const FVector& Direction) const;
	/** @return Spin that a turning push gives the body. */
	FVector GetSpinFrom(const FVector& Torque) const;
	void UpdatePose();

	void UpdateLeg(const FPDLeg& RigLeg, FDeadLeg& Leg, const FVector& Claw, double Seconds);
	FVector GetCurledTip(const FPDLeg& RigLeg, const FDeadLeg& Leg) const;
	/** Turns the parts of a leg from where it let go into the curl. */
	void Curl(const FPDLeg& RigLeg, const FDeadLeg& Leg, FPDLeg::FPose& OutPose) const;
	/** Turns a leg that lies below the ground up about its hip, no further than needed. */
	void LiftOffGround(const FPDLeg& RigLeg, FDeadLeg& Leg, double Seconds) const;
	/** @return Smallest turn that brings the end of this arm at least so high above the hip. */
	FQuat GetSwingUp(const FVector& Arm, double LeastHeight) const;
	/** @return The same, but only turning about the axis from hip to knee. */
	FQuat GetRollUp(const FVector& Axis, const FVector& Arm, double LeastHeight) const;
};
