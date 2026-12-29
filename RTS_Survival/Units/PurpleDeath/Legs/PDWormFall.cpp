// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDWormFall.h"

#include "PDLegsGrabPlan.h"
#include "PDWormCoil.h"

namespace PDWormFallPrivate
{
	constexpr double StepSeconds = 1.0 / 120.0;
	constexpr int32 MostSteps = 8;
	constexpr double Gravity = 980.0;
	constexpr double AirDrag = 0.8;
	constexpr double GroundDrag = 14.0;
	constexpr int32 NumRounds = 14;
	// Of the length of a bone, how much of it stays between two joints that are one apart: about 25 degrees.
	constexpr double ShortestSpan = 1.952;
	// The body gets thinner to the tail over this share of it.
	constexpr double TaperShare = 0.35;
	constexpr double TailRadius = 0.2;
	constexpr double LiesAt = 0.92;
	// Deeper in the ground than this many radii, the soil holds it.
	constexpr double HeldDepth = 0.9;
	// It writhes, weaker and weaker, and quivers once more when it lies.
	constexpr double WritheSeconds = 0.9;
	constexpr double WrithePush = 1500.0;
	constexpr double QuiverFrom = 2.1;
	constexpr double QuiverSeconds = 0.5;
	constexpr double QuiverPush = 420.0;
	constexpr double StillSpeed = 6.0;
	constexpr double CalmsFrom = 3.0;
	constexpr double CalmsOver = 3.0;
	constexpr double MostLift = 14.0;
}

void FPDWormFall::Start(const FPDWormRig& Rig, const FPDWormPose& Pose, const TArray<FVector>& Before, const double FrameSeconds,
	const double GroundHeight, const uint32 Seed)
{
	using namespace PDWormFallPrivate;
	M_Seconds = 0.0;
	M_StillSeconds = 0.0;
	M_Rest = 0.0;
	M_Phase = 2.3 * (Seed % 89);
	M_HeadLength = Rig.HeadLength;
	M_Lengths = Rig.Lengths;
	M_Links.Reset();
	const int32 NumJoints = Pose.Joints.Num();
	for (int32 Joint = 0; Joint <= NumJoints; ++Joint)
	{
		// The last link is the mouth.
		const bool bIsMouth = Joint == NumJoints;
		const int32 Bone = FMath::Min(Joint, NumJoints - 1);
		const FVector Forward = Pose.Rotations[Bone].GetForwardVector() * (bIsMouth ? M_HeadLength : 0.0);
		FLink& Link = M_Links.AddDefaulted_GetRef();
		Link.Place = Pose.Joints[Bone] + Forward;
		const FVector Speed = Before.Num() == NumJoints && FrameSeconds > 0.0
			? (Pose.Joints[Bone] - Before[Bone]) / FrameSeconds : FVector::ZeroVector;
		Link.Last = Link.Place - Speed * StepSeconds;
		Link.Up = Pose.Rotations[Bone].GetUpVector();
		Link.Ground = GroundHeight;
		const double Taper = FMath::Min(TailRadius + (1.0 - TailRadius) * Joint / (TaperShare * NumJoints), 1.0);
		Link.Radius = Rig.BodyRadius * (bIsMouth ? 0.6 : Taper);
		Link.Buried = FMath::Max(GroundHeight + LiesAt * Link.Radius - Link.Place.Z, 0.0);
		Link.Looseness = Link.Place.Z < GroundHeight - HeldDepth * Link.Radius ? 0.0 : 1.0;
	}
}

void FPDWormFall::Pull(FLink& First, FLink& Second, const double Wanted)
{
	const double Both = First.Looseness + Second.Looseness;
	const FVector Between = Second.Place - First.Place;
	const double Distance = Between.Size();
	if (Both <= 0.0 || Distance < UE_DOUBLE_KINDA_SMALL_NUMBER)
	{
		return;
	}
	const FVector Change = Between * ((Distance - Wanted) / (Distance * Both));
	First.Place += Change * First.Looseness;
	Second.Place -= Change * Second.Looseness;
}

void FPDWormFall::KeepShape(const FPDWormRig& Rig)
{
	using namespace PDWormFallPrivate;
	const auto GetLength = [&](const int32 Bone)
	{
		return Bone < Rig.Lengths.Num() ? Rig.Lengths[Bone] : M_HeadLength;
	};
	for (int32 Link = 0; Link + 2 < M_Links.Num(); ++Link)
	{
		// Not sharper than its joints can bend.
		const double Shortest = 0.5 * ShortestSpan * (GetLength(Link) + GetLength(Link + 1));
		if (FVector::DistSquared(M_Links[Link].Place, M_Links[Link + 2].Place) < Shortest * Shortest)
		{
			Pull(M_Links[Link], M_Links[Link + 2], Shortest);
		}
	}
	for (int32 Link = 0; Link + 1 < M_Links.Num(); ++Link)
	{
		Pull(M_Links[Link], M_Links[Link + 1], GetLength(Link));
	}
}

void FPDWormFall::Step()
{
	using namespace PDWormFallPrivate;
	const double Writhes = FMath::Square(FMath::Max(1.0 - M_Seconds / WritheSeconds, 0.0));
	const double Quiver = (M_Seconds - QuiverFrom) / QuiverSeconds;
	const double Quivers = Quiver > 0.0 && Quiver < 1.0 ? FMath::Sin(UE_DOUBLE_PI * Quiver) : 0.0;
	const double Moves = 1.0 - FMath::Clamp((M_Seconds - CalmsFrom) / CalmsOver, 0.0, 1.0);
	for (int32 Index = 0; Index < M_Links.Num(); ++Index)
	{
		FLink& Link = M_Links[Index];
		const FVector Speed = (Link.Place - Link.Last) / StepSeconds;
		Link.Last = Link.Place;
		if (Link.Looseness <= 0.0)
		{
			continue;
		}
		const bool bLies = Link.Place.Z < Link.Ground + 1.1 * Link.Radius;
		const FVector Aside = FVector::CrossProduct(FVector::UpVector,
			M_Links[FMath::Min(Index + 1, M_Links.Num() - 1)].Place - M_Links[FMath::Max(Index - 1, 0)].Place).GetSafeNormal();
		const double Wave = FMath::Sin(0.75 * Index - 13.0 * M_Seconds + M_Phase);
		// The body still holds part of its weight at first, so the raised part sinks before it drops.
		const FVector Push = Aside * (Wave * (Writhes * WrithePush + Quivers * QuiverPush)) -
			FVector::UpVector * (Gravity * (1.0 - 0.6 * Writhes));
		Link.Place += (Speed * FMath::Exp(-(bLies ? GroundDrag : AirDrag) * StepSeconds) + Push * StepSeconds) * (StepSeconds * Moves);
	}
}

void FPDWormFall::KeepOut(const FPDGrabTarget* Vehicle, const FTransform& Hull)
{
	using namespace PDWormFallPrivate;
	for (FLink& Link : M_Links)
	{
		if (Link.Looseness <= 0.0)
		{
			continue;
		}
		const double Lowest = Link.Ground + LiesAt * Link.Radius - Link.Buried;
		if (Link.Place.Z < Lowest)
		{
			// Flesh does not bounce.
			Link.Place.Z = Lowest;
			Link.Last.Z = Lowest;
		}
		if (not Vehicle)
		{
			continue;
		}
		const FVector OnHull = Hull.InverseTransformPosition(Link.Place);
		bool bIsTurret = false;
		const double Height = Vehicle->GetHeight(OnHull, bIsTurret) + LiesAt * Link.Radius;
		if (OnHull.Z < Height)
		{
			// Slowly, so that it slumps down beside the vehicle instead of being thrown up.
			const FVector Lift = Hull.GetRotation().GetUpVector() * FMath::Min(Height - OnHull.Z, MostLift);
			Link.Place += Lift;
			Link.Last = FVector(Link.Last.X, Link.Last.Y, Link.Place.Z);
		}
	}
}

void FPDWormFall::Update(const FPDWormRig& Rig, const FPDGrabTarget* Vehicle, const FTransform& Hull, const double Seconds)
{
	using namespace PDWormFallPrivate;
	M_Rest = FMath::Min(M_Rest + Seconds, MostSteps * StepSeconds);
	double Fastest = 0.0;
	while (M_Rest >= StepSeconds)
	{
		M_Rest -= StepSeconds;
		M_Seconds += StepSeconds;
		Step();
		for (int32 Round = 0; Round < NumRounds; ++Round)
		{
			KeepShape(Rig);
		}
		KeepOut(Vehicle, Hull);
		for (const FLink& Link : M_Links)
		{
			Fastest = FMath::Max(Fastest, FVector::Dist(Link.Place, Link.Last) / StepSeconds);
		}
	}
	const bool bIsStill = Fastest < StillSpeed && M_Seconds > QuiverFrom + QuiverSeconds;
	M_StillSeconds = bIsStill ? M_StillSeconds + Seconds : M_StillSeconds;
	Untwist();
}

void FPDWormFall::Untwist()
{
	constexpr int32 NumTwistRounds = 6;
	TArray<FQuat> Bends;
	FVector Before = (M_Links[1].Place - M_Links[0].Place).GetSafeNormal();
	for (int32 Index = 0; Index + 1 < M_Links.Num(); ++Index)
	{
		const FVector Direction = (M_Links[Index + 1].Place - M_Links[Index].Place).GetSafeNormal();
		const FVector Square = M_Links[Index].Up - Direction * FVector::DotProduct(M_Links[Index].Up, Direction);
		M_Links[Index].Up = Square.GetSafeNormal();
		// Carries an up side from the last bone on to this one without a twist.
		Bends.Add(FQuat::FindBetweenNormals(Before, Direction));
		Before = Direction;
	}
	for (int32 Round = 0; Round < NumTwistRounds; ++Round)
	{
		for (int32 Index = 0; Index < Bends.Num(); ++Index)
		{
			const FVector FromTail = Index > 0 ? Bends[Index].RotateVector(M_Links[Index - 1].Up) : M_Links[Index].Up;
			const FVector FromHead = Index + 1 < Bends.Num() ? Bends[Index + 1].UnrotateVector(M_Links[Index + 1].Up) : M_Links[Index].Up;
			const FVector Even = (M_Links[Index].Up + (FromTail + FromHead) * 0.5).GetSafeNormal();
			M_Links[Index].Up = Even.IsZero() ? M_Links[Index].Up : Even;
		}
	}
}

void FPDWormFall::Draw(FPDWormPose& Pose) const
{
	TArray<FVector> Ups;
	for (int32 Joint = 0; Joint < Pose.Joints.Num(); ++Joint)
	{
		// What is left of a wrong length after the last round is not drawn.
		const FVector Before = Joint > 0 ? Pose.Joints[Joint - 1] : M_Links[0].Place;
		const double Length = Joint > 0 ? M_Lengths[Joint - 1] : 0.0;
		Pose.Joints[Joint] = Before + (M_Links[Joint].Place - Before).GetSafeNormal() * Length;
		Ups.Add(M_Links[Joint].Up);
	}
	Pose.Turn(Ups, (M_Links.Last().Place - M_Links[M_Links.Num() - 2].Place).GetSafeNormal());
}
