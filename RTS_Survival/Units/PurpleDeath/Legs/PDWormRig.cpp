// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDWormRig.h"

namespace PDWormRigPrivate
{
	// The rest pose lies this much higher than the body is thick, so that rings and hooks clear the ground.
	constexpr double RadiusOfHeight = 0.915;
	// Without a socket the mouth is this far in front of the jaw joints.
	constexpr double JawReach = 1.6;
	constexpr int32 FewestBones = 6;

	bool StartsWith(const FString& Name, const TCHAR* Start)
	{
		return Name.StartsWith(Start);
	}
}

bool FPDWormRig::Read(const TArray<FPDRigBone>& InBones, FString& OutProblem)
{
	using namespace PDWormRigPrivate;
	*this = FPDWormRig();
	Bones = InBones;
	for (int32 Bone = 0; Bone < Bones.Num(); ++Bone)
	{
		if (StartsWith(Bones[Bone].Name, TEXT("spine_")))
		{
			Spine.Add(Bone);
		}
		Stylet = Bones[Bone].Name == TEXT("stylet") ? Bone : Stylet;
		Head = Bones[Bone].Name == TEXT("head") ? Bone : Head;
	}
	if (Spine.Num() < FewestBones || Head == INDEX_NONE)
	{
		OutProblem = FString::Printf(TEXT("a worm needs a head and at least %d spine bones, this has %d"), FewestBones, Spine.Num());
		return false;
	}
	for (int32 Index = 0; Index < Spine.Num(); ++Index)
	{
		const int32 Next = Index + 1 < Spine.Num() ? Spine[Index + 1] : Head;
		const double Step = FVector::Dist(Bones[Spine[Index]].RestPose.GetLocation(), Bones[Next].RestPose.GetLocation());
		if (Bones[Next].Parent != Spine[Index] || Step < 1.0)
		{
			OutProblem = FString::Printf(TEXT("spine bone %d does not lead to the next one"), Index + 1);
			return false;
		}
		Lengths.Add(Step);
		Length += Step;
	}
	const FVector HeadPlace = Bones[Head].RestPose.GetLocation();
	BodyRadius = HeadPlace.Z * RadiusOfHeight;
	for (int32 Bone = 0; Bone < Bones.Num(); ++Bone)
	{
		if (not StartsWith(Bones[Bone].Name, TEXT("jaw_")))
		{
			continue;
		}
		const FVector FromHead = Bones[Bone].RestPose.GetLocation() - HeadPlace;
		const FVector Out = FVector(0.0, FromHead.Y, FromHead.Z).GetSafeNormal();
		Jaws.Add({Bone, FVector::CrossProduct(FVector::ForwardVector, Out)});
		HeadLength = FMath::Max(HeadLength, FromHead.X * JawReach);
	}
	HeadLength = FMath::Max(HeadLength, BodyRadius);
	return true;
}

double FPDWormRig::GetLongestBone() const
{
	double Longest = 0.0;
	for (const double Bone : Lengths)
	{
		Longest = FMath::Max(Longest, Bone);
	}
	return Longest;
}
