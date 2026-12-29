// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDWormPose.h"

namespace PDWormPosePrivate
{
	// Largest bend at one joint, in radians: 25 degrees.
	constexpr double LargestBend = 0.436;
	constexpr int32 NumLimitRounds = 14;
	// It also bends this many joints on the rails before the free part, so that the bend is spread.
	constexpr int32 NumJointsBefore = 1;
	// On its way the head points along this last piece of it, so that a small corner does not jerk it.
	constexpr double HeadLooksBack = 40.0;
	// Fastest turn of a free bone, in radians per second.
	constexpr double FastestTurn = 22.0;
}

FQuat FPDWormPose::MakeTurn(const FVector& Direction, const FVector& Up)
{
	const FQuat Swing = FQuat::FindBetweenNormals(FVector::ForwardVector, Direction);
	const FVector Swung = Swing.RotateVector(FVector::UpVector);
	const FVector Square = (Up - Direction * FVector::DotProduct(Up, Direction)).GetSafeNormal();
	const double Angle = FMath::Atan2(FVector::DotProduct(FVector::CrossProduct(Swung, Square), Direction),
		FVector::DotProduct(Swung, Square));
	return FQuat(Direction, Angle) * Swing;
}

void FPDWormPose::Lay(const FPDWormRig& Rig, const TArray<FPDWormPoint>& Way, const double FreeLength,
	const double Seconds, const double TurnSeconds)
{
	const int32 NumSpine = Rig.Spine.Num();
	Joints.SetNum(NumSpine + 1);
	TArray<FVector> Ups;
	Ups.SetNum(NumSpine + 1);
	int32 Segment = Way.Num() - 2;
	Joints[NumSpine] = Way.Last().Position;
	Ups[NumSpine] = Way.Last().Up;
	const FVector TailDirection = (Way[1].Position - Way[0].Position).GetSafeNormal();
	for (int32 Bone = NumSpine - 1; Bone >= 0; --Bone)
	{
		const FVector& From = Joints[Bone + 1];
		const double Reach = Rig.Lengths[Bone];
		while (Segment >= 0 && FVector::DistSquared(Way[Segment].Position, From) < Reach * Reach)
		{
			--Segment;
		}
		if (Segment < 0)
		{
			// Behind the end of the way it goes on straight.
			Joints[Bone] = From - TailDirection * Reach;
			Ups[Bone] = Way[0].Up;
			continue;
		}
		// Where the way leaves the ball round the last joint.
		const FVector Along = Way[Segment + 1].Position - Way[Segment].Position;
		const FVector Out = Way[Segment].Position - From;
		const double A = FVector::DotProduct(Along, Along);
		const double B = FVector::DotProduct(Along, Out);
		const double C = FVector::DotProduct(Out, Out) - Reach * Reach;
		const double Root = FMath::Sqrt(FMath::Max(B * B - A * C, 0.0));
		const double Share = A > 0.0 ? FMath::Clamp((-B - Root) / A, 0.0, 1.0) : 0.0;
		Joints[Bone] = Way[Segment].Position + Along * Share;
		Ups[Bone] = FMath::Lerp(Way[Segment].Up, Way[Segment + 1].Up, Share);
	}
	FVector HeadDirection = GetEndDirection(Way, FreeLength > 0.0 ? 0.0 : PDWormPosePrivate::HeadLooksBack);
	int32 First = NumSpine;
	for (double Free = FreeLength; Free > 0.0 && First > 1; --First)
	{
		Free -= Rig.Lengths[First - 1];
	}
	// Once free a joint stays so until the whole body lies on its way again; else it would jump back onto it.
	First = FMath::Max(First - PDWormPosePrivate::NumJointsBefore, 1);
	First = FirstFree != INDEX_NONE ? FMath::Min(First, FirstFree) : First;
	FirstFree = FreeLength > 0.0 ? First : INDEX_NONE;
	if (FirstFree != INDEX_NONE)
	{
		LimitBends(Rig, FirstFree, HeadDirection);
	}
	if (FirstFree != INDEX_NONE && Seconds > 0.0 && M_Directions.Num() == Joints.Num())
	{
		const double Most = FMath::Min(PDWormPosePrivate::FastestTurn * Seconds, 1.5);
		LimitTurns(Rig, FirstFree, Most, 1.0 - FMath::Exp(-Seconds / TurnSeconds), HeadDirection);
	}
	KeepDirections(HeadDirection);
	Turn(Ups, HeadDirection);
}

FVector FPDWormPose::GetEndDirection(const TArray<FPDWormPoint>& Way, const double Length)
{
	int32 Index = Way.Num() - 2;
	while (Index > 0 && FVector::Dist(Way.Last().Position, Way[Index].Position) < Length)
	{
		--Index;
	}
	return (Way.Last().Position - Way[Index].Position).GetSafeNormal();
}

void FPDWormPose::KeepDirections(const FVector& HeadDirection)
{
	M_Directions.SetNum(Joints.Num());
	for (int32 Bone = 0; Bone + 1 < Joints.Num(); ++Bone)
	{
		M_Directions[Bone] = (Joints[Bone + 1] - Joints[Bone]).GetSafeNormal();
	}
	M_Directions.Last() = HeadDirection;
}

FVector FPDWormPose::KeepNear(const FVector& Direction, const FVector& Axis, const double Angle)
{
	const double Cosine = FVector::DotProduct(Direction, Axis);
	const FVector Aside = (Direction - Axis * Cosine).GetSafeNormal();
	return Cosine >= FMath::Cos(Angle) || Aside.IsZero() ? Direction : Axis * FMath::Cos(Angle) + Aside * FMath::Sin(Angle);
}

void FPDWormPose::LimitTurns(const FPDWormRig& Rig, const int32 First, const double Most, const double Follows,
	FVector& HeadDirection)
{
	using namespace PDWormPosePrivate;
	const int32 Last = Joints.Num() - 1;
	FVector Before = (Joints[First] - Joints[First - 1]).GetSafeNormal();
	FVector Start = Joints[First];
	for (int32 Joint = First; Joint < Last; ++Joint)
	{
		const FVector Wanted = FMath::Lerp(M_Directions[Joint], (Joints[Joint + 1] - Start).GetSafeNormal(), Follows).GetSafeNormal();
		Before = KeepNear(KeepNear(Wanted, M_Directions[Joint], Most), Before, LargestBend);
		Start = Joints[Joint + 1];
		Joints[Joint + 1] = Joints[Joint] + Before * Rig.Lengths[Joint];
	}
	HeadDirection = FMath::Lerp(M_Directions[Last], HeadDirection, Follows).GetSafeNormal();
	HeadDirection = KeepNear(KeepNear(HeadDirection, M_Directions[Last], Most), Before, LargestBend);
}

void FPDWormPose::LimitBends(const FPDWormRig& Rig, const int32 First, FVector& HeadDirection)
{
	using namespace PDWormPosePrivate;
	const int32 Last = Joints.Num() - 1;
	const FVector Target = Joints[Last];
	const FVector WantedHead = HeadDirection;
	const FVector Base = (Joints[First] - Joints[First - 1]).GetSafeNormal();
	for (int32 Round = 0; Round < NumLimitRounds; ++Round)
	{
		// From the head back, with the head at its place, and then from the ground on, which has the last word.
		FVector Next = WantedHead;
		Joints[Last] = Target;
		for (int32 Joint = Last - 1; Joint > First; --Joint)
		{
			Next = KeepNear((Joints[Joint + 1] - Joints[Joint]).GetSafeNormal(), Next, LargestBend);
			Joints[Joint] = Joints[Joint + 1] - Next * Rig.Lengths[Joint];
		}
		FVector Before = Base;
		for (int32 Joint = First; Joint < Last; ++Joint)
		{
			Before = KeepNear((Joints[Joint + 1] - Joints[Joint]).GetSafeNormal(), Before, LargestBend);
			Joints[Joint + 1] = Joints[Joint] + Before * Rig.Lengths[Joint];
		}
		HeadDirection = KeepNear(WantedHead, Before, LargestBend);
		if (FVector::DistSquared(Joints[Last], Target) < 0.01)
		{
			return;
		}
	}
}

void FPDWormPose::Turn(const TArray<FVector>& Ups, const FVector& HeadDirection)
{
	const int32 Last = Joints.Num() - 1;
	Rotations.SetNum(Joints.Num());
	Swellings.Init(1.0, Joints.Num());
	for (int32 Bone = 0; Bone <= Last; ++Bone)
	{
		const FVector Direction = Bone < Last ? (Joints[Bone + 1] - Joints[Bone]).GetSafeNormal() : HeadDirection;
		Rotations[Bone] = MakeTurn(Direction.IsZero() ? (Joints[Last] - Joints[Last - 1]).GetSafeNormal() : Direction, Ups[Bone]);
	}
}

double FPDWormPose::GetSharpestBend() const
{
	double Sharpest = 0.0;
	for (int32 Bone = 1; Bone < Rotations.Num(); ++Bone)
	{
		const double Cosine = FVector::DotProduct(Rotations[Bone].GetForwardVector(), Rotations[Bone - 1].GetForwardVector());
		Sharpest = FMath::Max(Sharpest, FMath::Acos(FMath::Clamp(Cosine, -1.0, 1.0)));
	}
	return Sharpest;
}
