// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

/** One bone of a skeleton at rest, in component space. */
struct FPDRigBone
{
	FString Name;
	int32 Parent = INDEX_NONE;
	FTransform RestPose;
};

/**
 * One leg: two or three stiff parts from the hip to the claw. All positions are in the component space of the rest pose,
 * so a body that has moved is handled by moving the claw into the space of the resting body.
 */
struct RTS_SURVIVAL_API FPDLeg
{
	static constexpr int32 MaxParts = 3;

	int32 Number = 0;
	int32 NumParts = 0;
	// Hip, knee(s) and the claw's tip.
	int32 Bones[MaxParts + 1] = {INDEX_NONE, INDEX_NONE, INDEX_NONE, INDEX_NONE};
	FVector RestJoints[MaxParts + 1];
	FQuat RestRotations[MaxParts + 1];
	double PartLengths[MaxParts] = {0.0, 0.0, 0.0};
	double Length = 0.0;
	double MinReach = 0.0;
	// The third part is short: a foot that stays upright under two long parts.
	bool bHasFoot = false;

	/** Works the lengths and the bending plane out once the joints are filled in. */
	void Prepare();

	const FVector& GetHip() const { return RestJoints[0]; }
	const FVector& GetRestTip() const { return RestJoints[NumParts]; }

	/** Joints and bone rotations of a solved leg, in the space of the resting body. */
	struct FPose
	{
		FVector Joints[MaxParts + 1];
		FQuat Rotations[MaxParts + 1];
	};

	/**
	 * @brief Reaches for the claw's place without ever stretching a part or turning a knee over: the leg swings as a
	 * whole towards it and then only opens or closes along its own bending plane.
	 * @param Tip Wanted place of the claw. Out of reach, the leg points at it.
	 * @param OutPose The solved leg.
	 */
	void Solve(const FVector& Tip, FPose& OutPose) const;

private:
	// Direction of the resting leg seen from above, its direction from hip to claw, and the side its knees point to.
	FVector M_RestHeading = FVector::ForwardVector;
	FVector M_RestDirection = FVector::ForwardVector;
	FVector M_RestPole = FVector::UpVector;
	FVector M_RestPartDirections[MaxParts];
	// Bends of a leg of three parts at rest, in radians. Opened and closed together, they keep its shape.
	double M_RestBends[MaxParts - 1] = {0.0, 0.0};
	// Closed further than this the leg would open again on the other side.
	double M_MostClosed = 1.0;

	/** @return The joint that the long parts reach for: the ankle above a foot, or else the claw. */
	int32 GetReachJoint() const { return bHasFoot ? NumParts - 1 : NumParts; }
	FQuat GetTurn(const FVector& ToTip) const;
	/** @return Direction of the foot from ankle to claw; it only leans when the ankle would be out of reach. */
	FVector GetFootDirection(const FVector& ToTip) const;
	void PlaceFoot(const FVector& ToTip, const FVector& FootDirection, FPose& OutPose) const;
	FQuat GetSwing(const FVector& Direction, const FVector& ToTip) const;
	void PlaceJointsOfTwo(double Distance, FVector2D (&OutJoints)[MaxParts + 1]) const;
	void PlaceJointsOfThree(double Distance, FVector2D (&OutJoints)[MaxParts + 1]) const;
	void FindMostClosed();
	double GetReachAtBend(double BendScale, FVector2D (&OutJoints)[MaxParts + 1]) const;
};

/** Hair of the fringe, front to back. */
struct FPDFringeHair
{
	int32 Bone = INDEX_NONE;
	// 0 at the front of its side, 1 at the back.
	double Along = 0.0;
	bool bIsLeft = false;
	FVector RestLocation = FVector::ZeroVector;
	double Length = 0.0;
};

/** A tooth or jaw that opens away from the middle of its ring. */
struct FPDJaw
{
	int32 Bone = INDEX_NONE;
	// Turning about this axis by a positive angle opens it.
	FVector Hinge = FVector::UpVector;
};

/** Part of the volume of a creature, in component space at rest. It is what strikes the ground when the creature falls. */
struct FPDHullBall
{
	FVector Centre = FVector::ZeroVector;
	double Radius = 0.0;
};

/** Everything that the legs code finds in a skeleton by the agreed bone names. */
struct RTS_SURVIVAL_API FPDLegRig
{
	int32 Body = INDEX_NONE;
	int32 Head = INDEX_NONE;
	TArray<FPDJaw> Jaws;
	TArray<int32> Tail;
	// In the order around the body, so neighbours in the list are neighbours on the creature.
	TArray<FPDLeg> Legs;
	TArray<FPDFringeHair> Fringe;
	TArray<FPDRigBone> Bones;
	// Body and head without the legs. Read guesses it from the bones; the shapes of the physics asset are better.
	TArray<FPDHullBall> Hull;

	/** Longest leg, or half the body of a creature without legs: the measure for all distances of the tuning. */
	double Size = 100.0;
	FVector HipCentre = FVector::ZeroVector;
	// Tip of the sting below the body, in component space. Measure guesses it; the socket of the mesh is better.
	FVector Sting = FVector::ZeroVector;

	/**
	 * @brief Finds the legs and free parts by name.
	 * @param InBones The whole skeleton, parents before children.
	 * @param OutProblem Empty, or what is wrong with the skeleton in words for the person who made it.
	 * @return False without a body bone; a leg with a mistake is left out and reported.
	 */
	bool Read(TArray<FPDRigBone> InBones, FString& OutProblem);

	bool GetIsUnderBody(int32 Bone) const;

	/** @brief Takes the volume from known shapes. Those that touch the ground at rest carry a vehicle and are left out. */
	void SetHull(TConstArrayView<FPDHullBall> Shapes);

private:
	int32 FindBone(const FString& Name) const;
	void ReadLegs(FString& OutProblem);
	void ReadLeg(int32 Number, FString& OutProblem);
	void ReadFringe();
	void ReadFreeParts();
	void ReadJaws();
	void Measure();
	void GuessHull();
};
