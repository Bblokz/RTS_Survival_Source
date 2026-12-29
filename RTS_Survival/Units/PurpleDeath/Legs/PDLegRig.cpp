// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDLegRig.h"

namespace PDLegRigPrivate
{
	// Volume of a creature without a physics asset, in shares of its legs.
	constexpr double SmallestTrunk = 0.12;
	constexpr double HeadAboveNeck = 0.3;
	constexpr double HeadRadius = 0.23;
	// A shape lower than this share of its radius stands on the ground.
	constexpr double HangsFree = 0.15;
	// A sting that nobody marked ends at this share of the height of the hips.
	constexpr double GuessedSting = 0.4;

	constexpr int32 MaxLegs = 12;
	constexpr int32 MaxHairsPerSide = 40;
	constexpr int32 MaxTailBones = 24;
	// A leg never opens quite straight: there the knee has no side any more.
	constexpr double MaxOpening = 0.998;
	// Seen from above, a claw this close to the hip (as a share of the leg) no longer decides where the leg points.
	constexpr double UnderHip = 0.12;
	// A leg turns about a point this share of its length inside of its hip.
	constexpr double TurnsInside = 0.3;
	constexpr int32 BendSteps = 14;
	constexpr int32 ClosingSteps = 30;
	constexpr double ClosingStep = 0.1;
	constexpr double SmallestBend = 0.05;
	// A third part shorter than this share of the two before it together is a foot.
	constexpr double LongestFoot = 0.18;
	// Share of the leg's own leaning that a foot takes over.
	constexpr double FootLean = 0.15;

	FQuat GetTurnAboutUp(const FVector& From, const FVector& To)
	{
		return FQuat(FVector::UpVector, FMath::Atan2(From.X * To.Y - From.Y * To.X, From.X * To.X + From.Y * To.Y));
	}

	FVector GetFlat(const FVector& Vector)
	{
		return FVector(Vector.X, Vector.Y, 0.0);
	}
}

void FPDLeg::Prepare()
{
	using namespace PDLegRigPrivate;
	Length = 0.0;
	double Longest = 0.0;
	for (int32 Part = 0; Part < NumParts; ++Part)
	{
		PartLengths[Part] = FVector::Dist(RestJoints[Part], RestJoints[Part + 1]);
		Length += PartLengths[Part];
		Longest = FMath::Max(Longest, PartLengths[Part]);
	}
	bHasFoot = NumParts == MaxParts && PartLengths[2] < LongestFoot * (PartLengths[0] + PartLengths[1]);
	const int32 ReachJoint = GetReachJoint();
	M_RestDirection = (RestJoints[ReachJoint] - GetHip()).GetSafeNormal();
	FVector Heading = GetFlat(GetRestTip() - GetHip());
	if (Heading.Size() < UnderHip * Length)
	{
		Heading = GetFlat(RestJoints[1] - GetHip());
	}
	M_RestHeading = Heading.GetSafeNormal();

	// The side of the line from hip to claw that the knees are on.
	FVector KneeSide = FVector::ZeroVector;
	for (int32 Joint = 1; Joint < ReachJoint; ++Joint)
	{
		const FVector FromHip = RestJoints[Joint] - GetHip();
		KneeSide += FromHip - M_RestDirection * FVector::DotProduct(FromHip, M_RestDirection);
	}
	if (KneeSide.Size() < UE_DOUBLE_KINDA_SMALL_NUMBER)
	{
		KneeSide = FVector::UpVector - M_RestDirection * M_RestDirection.Z;
	}
	M_RestPole = KneeSide.GetSafeNormal();

	double Headings[MaxParts] = {0.0, 0.0, 0.0};
	for (int32 Part = 0; Part < NumParts; ++Part)
	{
		M_RestPartDirections[Part] = (RestJoints[Part + 1] - RestJoints[Part]).GetSafeNormal();
		Headings[Part] = FMath::Atan2(FVector::DotProduct(M_RestPartDirections[Part], M_RestPole),
			FVector::DotProduct(M_RestPartDirections[Part], M_RestDirection));
	}
	for (int32 Bend = 0; Bend < NumParts - 1; ++Bend)
	{
		M_RestBends[Bend] = Headings[Bend + 1] - Headings[Bend];
	}
	if (NumParts == MaxParts && FMath::Abs(M_RestBends[0]) + FMath::Abs(M_RestBends[1]) < SmallestBend)
	{
		M_RestBends[0] = -SmallestBend;
		M_RestBends[1] = -SmallestBend;
	}
	if (bHasFoot)
	{
		// However the foot stands, the ankle is never closer than the two long parts can fold.
		MinReach = FMath::Abs(PartLengths[0] - PartLengths[1]) + PartLengths[2];
		return;
	}
	MinReach = FMath::Max(2.0 * Longest - Length, 0.0);
	if (NumParts == MaxParts)
	{
		FindMostClosed();
	}
}

void FPDLeg::FindMostClosed()
{
	using namespace PDLegRigPrivate;
	FVector2D Joints[MaxParts + 1];
	MinReach = GetReachAtBend(1.0, Joints);
	for (int32 Step = 1; Step <= ClosingSteps; ++Step)
	{
		const double Closing = 1.0 + Step * ClosingStep;
		const double Reach = GetReachAtBend(Closing, Joints);
		if (Reach >= MinReach)
		{
			return;
		}
		MinReach = Reach;
		M_MostClosed = Closing;
	}
}

FQuat FPDLeg::GetTurn(const FVector& ToTip) const
{
	using namespace PDLegRigPrivate;
	// Seen from further inside the body, so that a claw under its own hip does not turn the leg around.
	return GetTurnAboutUp(M_RestHeading, GetFlat(ToTip) + M_RestHeading * (TurnsInside * Length));
}

FVector FPDLeg::GetFootDirection(const FVector& ToTip) const
{
	using namespace PDLegRigPrivate;
	const double Distance = ToTip.Size();
	const FVector Along = ToTip / Distance;
	const FQuat Turn = GetTurn(ToTip);
	const FQuat LegLean = FQuat::FindBetweenNormals(Turn.RotateVector((GetRestTip() - GetHip()).GetSafeNormal()), Along);
	const FVector Upright = FQuat::Slerp(FQuat::Identity, LegLean, FootLean).RotateVector(Turn.RotateVector(M_RestPartDirections[2]));

	// The closer the foot lies along the leg, the closer its ankle is to the hip.
	const double Foot = PartLengths[2];
	const double AnkleReach = (PartLengths[0] + PartLengths[1]) * MaxOpening;
	const double LeastAlong = (Distance * Distance + Foot * Foot - AnkleReach * AnkleReach) / (2.0 * Distance * Foot);
	const double MostAngle = FMath::Acos(FMath::Clamp(LeastAlong, -1.0, 1.0));
	const double Angle = FMath::Acos(FMath::Clamp(FVector::DotProduct(Upright, Along), -1.0, 1.0));
	if (Angle <= MostAngle)
	{
		return Upright;
	}
	const FQuat ToLeg = FQuat::FindBetweenNormals(Upright, Along);
	return FQuat::Slerp(FQuat::Identity, ToLeg, (Angle - MostAngle) / Angle).RotateVector(Upright);
}

void FPDLeg::PlaceFoot(const FVector& ToTip, const FVector& FootDirection, FPose& OutPose) const
{
	const FQuat Turn = GetTurn(ToTip);
	const FQuat Lean = FQuat::FindBetweenNormals(Turn.RotateVector(M_RestPartDirections[2]), FootDirection);
	OutPose.Joints[3] = OutPose.Joints[2] + FootDirection * PartLengths[2];
	OutPose.Rotations[2] = Lean * Turn * RestRotations[2];
}

FQuat FPDLeg::GetSwing(const FVector& Direction, const FVector& ToTip) const
{
	const FQuat Turn = GetTurn(ToTip);
	return FQuat::FindBetweenNormals(Turn.RotateVector(M_RestDirection), Direction) * Turn;
}

void FPDLeg::PlaceJointsOfTwo(const double Distance, FVector2D (&OutJoints)[MaxParts + 1]) const
{
	const double Upper = PartLengths[0];
	const double Lower = PartLengths[1];
	const double Along = (Upper * Upper - Lower * Lower + Distance * Distance) / (2.0 * Distance);
	OutJoints[0] = FVector2D(0.0, 0.0);
	OutJoints[1] = FVector2D(Along, FMath::Sqrt(FMath::Max(Upper * Upper - Along * Along, 0.0)));
	OutJoints[2] = FVector2D(Distance, 0.0);
}

double FPDLeg::GetReachAtBend(const double BendScale, FVector2D (&OutJoints)[MaxParts + 1]) const
{
	double Heading = 0.0;
	OutJoints[0] = FVector2D(0.0, 0.0);
	for (int32 Part = 0; Part < NumParts; ++Part)
	{
		double HeadingSin;
		double HeadingCos;
		FMath::SinCos(&HeadingSin, &HeadingCos, Heading);
		OutJoints[Part + 1] = OutJoints[Part] + FVector2D(HeadingCos, HeadingSin) * PartLengths[Part];
		Heading += Part < NumParts - 1 ? M_RestBends[Part] * BendScale : 0.0;
	}
	return OutJoints[NumParts].Size();
}

void FPDLeg::PlaceJointsOfThree(const double Distance, FVector2D (&OutJoints)[MaxParts + 1]) const
{
	using namespace PDLegRigPrivate;
	double Open = 0.0;
	double Closed = M_MostClosed;
	for (int32 Step = 0; Step < BendSteps; ++Step)
	{
		const double Middle = 0.5 * (Open + Closed);
		(GetReachAtBend(Middle, OutJoints) > Distance ? Open : Closed) = Middle;
	}
	GetReachAtBend(0.5 * (Open + Closed), OutJoints);
	// Lay the bent leg along the line from hip to claw.
	const FVector2D End = OutJoints[NumParts].GetSafeNormal();
	for (int32 Joint = 1; Joint <= NumParts; ++Joint)
	{
		const FVector2D Point = OutJoints[Joint];
		OutJoints[Joint] = FVector2D(Point.X * End.X + Point.Y * End.Y, Point.Y * End.X - Point.X * End.Y);
	}
}

void FPDLeg::Solve(const FVector& Tip, FPose& OutPose) const
{
	const FVector ToTip = Tip - GetHip();
	const double WantedDistance = ToTip.Size();
	FVector Direction = WantedDistance > UE_DOUBLE_KINDA_SMALL_NUMBER ? ToTip / WantedDistance : M_RestDirection;
	double Distance = FMath::Clamp(WantedDistance, MinReach + UE_DOUBLE_KINDA_SMALL_NUMBER,
		Length * PDLegRigPrivate::MaxOpening);
	const FVector ToClaw = Direction * Distance;
	const FVector FootDirection = bHasFoot ? GetFootDirection(ToClaw) : FVector::ZeroVector;
	if (bHasFoot)
	{
		const FVector ToAnkle = ToClaw - FootDirection * PartLengths[2];
		Distance = ToAnkle.Size();
		Direction = ToAnkle / Distance;
	}
	FVector2D Flat[MaxParts + 1];
	if (NumParts == MaxParts && not bHasFoot)
	{
		PlaceJointsOfThree(Distance, Flat);
	}
	else
	{
		PlaceJointsOfTwo(Distance, Flat);
	}
	const FQuat Swing = GetSwing(Direction, ToTip);
	const FVector Pole = Swing.RotateVector(M_RestPole);
	OutPose.Joints[0] = GetHip();
	for (int32 Part = 0; Part < GetReachJoint(); ++Part)
	{
		OutPose.Joints[Part + 1] = GetHip() + Direction * Flat[Part + 1].X + Pole * Flat[Part + 1].Y;
		const FVector PartDirection = (OutPose.Joints[Part + 1] - OutPose.Joints[Part]) / PartLengths[Part];
		const FQuat Bend = FQuat::FindBetweenNormals(Swing.RotateVector(M_RestPartDirections[Part]), PartDirection);
		OutPose.Rotations[Part] = Bend * Swing * RestRotations[Part];
	}
	if (bHasFoot)
	{
		PlaceFoot(ToClaw, FootDirection, OutPose);
	}
	OutPose.Rotations[NumParts] = OutPose.Rotations[NumParts - 1] *
		(RestRotations[NumParts - 1].Inverse() * RestRotations[NumParts]);
}

int32 FPDLegRig::FindBone(const FString& Name) const
{
	for (int32 Bone = 0; Bone < Bones.Num(); ++Bone)
	{
		if (Bones[Bone].Name.Equals(Name, ESearchCase::IgnoreCase))
		{
			return Bone;
		}
	}
	return INDEX_NONE;
}

bool FPDLegRig::GetIsUnderBody(const int32 Bone) const
{
	int32 Current = Bone;
	while (Current != INDEX_NONE && Current != Body)
	{
		Current = Bones[Current].Parent;
	}
	return Current != INDEX_NONE;
}

bool FPDLegRig::Read(TArray<FPDRigBone> InBones, FString& OutProblem)
{
	*this = FPDLegRig();
	Bones = MoveTemp(InBones);
	OutProblem = FString();
	Body = FindBone(TEXT("body"));
	if (Body == INDEX_NONE)
	{
		OutProblem = TEXT("there is no bone 'body'.");
		return false;
	}
	ReadLegs(OutProblem);
	ReadFringe();
	ReadFreeParts();
	Measure();
	return true;
}

void FPDLegRig::ReadLegs(FString& OutProblem)
{
	for (int32 Number = 1; Number <= PDLegRigPrivate::MaxLegs; ++Number)
	{
		ReadLeg(Number, OutProblem);
	}
	// By angle around the body, so that the neighbours of a leg are the ones before and after it.
	FVector Middle = FVector::ZeroVector;
	for (const FPDLeg& Leg : Legs)
	{
		Middle += Leg.GetRestTip() / Legs.Num();
	}
	Legs.Sort([&Middle](const FPDLeg& First, const FPDLeg& Second)
	{
		const FVector FirstArm = First.GetRestTip() - Middle;
		const FVector SecondArm = Second.GetRestTip() - Middle;
		return FMath::Atan2(FirstArm.Y, FirstArm.X) < FMath::Atan2(SecondArm.Y, SecondArm.X);
	});
}

void FPDLegRig::ReadLeg(const int32 Number, FString& OutProblem)
{
	const FString Prefix = FString::Printf(TEXT("leg_%02d_"), Number);
	const int32 Tip = FindBone(Prefix + TEXT("tip"));
	if (Tip == INDEX_NONE)
	{
		return;
	}
	FPDLeg Leg;
	Leg.Number = Number;
	for (const TCHAR* const Part : {TEXT("a"), TEXT("b"), TEXT("c")})
	{
		const int32 Bone = FindBone(Prefix + Part);
		if (Bone != INDEX_NONE)
		{
			Leg.Bones[Leg.NumParts++] = Bone;
		}
	}
	Leg.Bones[Leg.NumParts] = Tip;
	bool bIsChain = Leg.NumParts >= 2 && GetIsUnderBody(Leg.Bones[0]);
	for (int32 Joint = 0; Joint <= Leg.NumParts; ++Joint)
	{
		bIsChain &= Joint == 0 || Bones[Leg.Bones[Joint]].Parent == Leg.Bones[Joint - 1];
		Leg.RestJoints[Joint] = Bones[Leg.Bones[Joint]].RestPose.GetLocation();
		Leg.RestRotations[Joint] = Bones[Leg.Bones[Joint]].RestPose.GetRotation();
	}
	if (not bIsChain)
	{
		OutProblem += FString::Printf(TEXT("leg %02d is no chain body > a > b (> c) > tip. "), Number);
		return;
	}
	Leg.Prepare();
	Legs.Add(Leg);
}

void FPDLegRig::ReadFringe()
{
	for (const bool bIsLeft : {true, false})
	{
		const int32 First = Fringe.Num();
		for (int32 Number = 1; Number <= PDLegRigPrivate::MaxHairsPerSide; ++Number)
		{
			const int32 Bone = FindBone(FString::Printf(TEXT("cilia_%s_%02d"), bIsLeft ? TEXT("l") : TEXT("r"), Number));
			if (Bone == INDEX_NONE)
			{
				continue;
			}
			FPDFringeHair Hair;
			Hair.Bone = Bone;
			Hair.bIsLeft = bIsLeft;
			Hair.RestLocation = Bones[Bone].RestPose.GetLocation();
			// The hairs reach down to about the ground.
			Hair.Length = Hair.RestLocation.Z;
			Fringe.Add(Hair);
		}
		const int32 NumOnSide = Fringe.Num() - First;
		for (int32 Index = 0; Index < NumOnSide; ++Index)
		{
			Fringe[First + Index].Along = static_cast<double>(Index) / FMath::Max(NumOnSide - 1, 1);
		}
	}
}

void FPDLegRig::ReadFreeParts()
{
	Head = FindBone(TEXT("head"));
	for (int32 Number = 1; Number <= PDLegRigPrivate::MaxTailBones; ++Number)
	{
		const int32 Bone = FindBone(FString::Printf(TEXT("tail_%02d"), Number));
		if (Bone != INDEX_NONE)
		{
			Tail.Add(Bone);
		}
	}
	ReadJaws();
}

void FPDLegRig::ReadJaws()
{
	FVector Middle = FVector::ZeroVector;
	for (int32 Bone = 0; Bone < Bones.Num(); ++Bone)
	{
		if (Bones[Bone].Name.StartsWith(TEXT("jaw_")))
		{
			Jaws.AddDefaulted_GetRef().Bone = Bone;
			Middle += Bones[Bone].RestPose.GetLocation();
		}
	}
	Middle /= FMath::Max(Jaws.Num(), 1);
	for (FPDJaw& Jaw : Jaws)
	{
		// The jaws point forward; square to that and to the line from the middle lies the hinge.
		const FVector Outward = Bones[Jaw.Bone].RestPose.GetLocation() - Middle;
		const FVector Hinge = FVector::CrossProduct(FVector::ForwardVector, Outward);
		Jaw.Hinge = Hinge.Size() > 1.0 ? Hinge.GetSafeNormal() : FVector::UpVector;
	}
}

void FPDLegRig::Measure()
{
	if (Legs.IsEmpty())
	{
		double Furthest = 0.0;
		for (const FPDRigBone& Bone : Bones)
		{
			Furthest = FMath::Max(Furthest, PDLegRigPrivate::GetFlat(Bone.RestPose.GetLocation()).Size());
		}
		Size = Furthest > 1.0 ? Furthest : Size;
		HipCentre = Bones[Body].RestPose.GetLocation();
		return;
	}
	Size = 0.0;
	for (const FPDLeg& Leg : Legs)
	{
		Size = FMath::Max(Size, Leg.Length);
		HipCentre += Leg.GetHip() / Legs.Num();
	}
	GuessHull();
	Sting = FVector(HipCentre.X, HipCentre.Y, PDLegRigPrivate::GuessedSting * HipCentre.Z);
}

void FPDLegRig::GuessHull()
{
	using namespace PDLegRigPrivate;
	double HipRadius = SmallestTrunk * Size;
	for (const FPDLeg& Leg : Legs)
	{
		HipRadius = FMath::Max(HipRadius, GetFlat(Leg.GetHip() - HipCentre).Size());
	}
	Hull.Reset();
	Hull.Add({HipCentre, HipRadius});
	const FVector Neck = Head == INDEX_NONE ? HipCentre : Bones[Head].RestPose.GetLocation();
	Hull.Add({Neck + FVector(0.0, 0.0, HeadAboveNeck * Size), HeadRadius * Size});
}

void FPDLegRig::SetHull(const TConstArrayView<FPDHullBall> Shapes)
{
	TArray<FPDHullBall> Free;
	for (const FPDHullBall& Shape : Shapes)
	{
		if (Shape.Centre.Z - Shape.Radius > PDLegRigPrivate::HangsFree * Shape.Radius)
		{
			Free.Add(Shape);
		}
	}
	if (not Free.IsEmpty())
	{
		Hull = MoveTemp(Free);
	}
}
