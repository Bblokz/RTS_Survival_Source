// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "PDLegRig.h"

/** One hook at the mouth. Turning it about its hinge opens it. */
struct FPDWormJaw
{
	int32 Bone = INDEX_NONE;
	FVector Hinge = FVector::RightVector;
};

/** The skeleton of a worm, read from the bone names: spine_01 at the tail up to the neck, head, jaw_*. */
struct RTS_SURVIVAL_API FPDWormRig
{
	TArray<FPDRigBone> Bones;
	// From tail to neck.
	TArray<int32> Spine;
	int32 Head = INDEX_NONE;
	TArray<FPDWormJaw> Jaws;
	// The needle in the mouth of a Lasher, or INDEX_NONE.
	int32 Stylet = INDEX_NONE;
	// Of each spine bone to the next joint; the last one reaches to the head.
	TArray<double> Lengths;
	// From the tail to the joint of the head.
	double Length = 0.0;
	// Half the thickness of the body where it is thickest.
	double BodyRadius = 0.0;
	// From the joint of the head to the mouth.
	double HeadLength = 0.0;

	/**
	 * @brief Finds the spine, the head and the jaws.
	 * @param InBones Bones of the mesh at rest, parents first.
	 * @param OutProblem What is wrong with them.
	 * @return False when this is no worm.
	 */
	bool Read(const TArray<FPDRigBone>& InBones, FString& OutProblem);
	double GetLongestBone() const;
};
