// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDWormSolver.h"

namespace PDWormDrawPrivate
{
	// A swelling runs along the body, as in every worm that works its way through soil.
	constexpr double Swelling = 0.05;
	constexpr double SwellingBones = 9.0;
	constexpr double RestingPulse = 1.6;
	constexpr double PulsePerCm = 0.012;
	constexpr double EndShare = 0.12;

	// The free part follows its muscles this much later: slowly on a vehicle, fast when it strikes from the ground.
	constexpr double TurnsOnVehicle = 0.04;
	constexpr double TurnsOutside = 0.015;

	constexpr double ScrewSpare = 20.0;
	constexpr int32 NumHalvings = 10;

	constexpr double SinksAfter = 6.0;
	constexpr double SinkSpeed = 45.0;
}

void FPDWormSolver::Draw(const double Seconds)
{
	using namespace PDWormDrawPrivate;
	if (M_Way == EPDWormWay::Screw)
	{
		DrawScrew();
	}
	else
	{
		M_Line.Reset();
		M_Line.Append(M_Trail.GetPoints());
		if (bM_HasVehicle)
		{
			for (const FPDWormPoint& Point : M_OnVehicle.GetPoints())
			{
				M_Line.Add({M_Hull.TransformPosition(Point.Position), M_Hull.GetRotation().RotateVector(Point.Up), 0.0});
			}
		}
		if (GetIsFree())
		{
			M_Line.Append(M_Arm.GetPoints());
		}
		const double FreeLength = GetIsFree() ? M_Arm.GetPoints().Last().Distance - M_Arm.GetPoints()[0].Distance : 0.0;
		M_Pose.Lay(M_Rig, M_Line, FreeLength, Seconds, bM_HasVehicle ? TurnsOnVehicle : TurnsOutside);
	}
	Swell(Seconds);
	FindHoles(Seconds);
}

FVector FPDWormSolver::GetScrewPlace(const double Distance, FVector& OutOuter) const
{
	using namespace PDWormDrawPrivate;
	const FPDWormPoint Axis = M_Trail.GetAt(Distance);
	const FVector Direction = (M_Trail.GetAt(Distance + ScrewSpare).Position - M_Trail.GetAt(Distance - ScrewSpare).Position).GetSafeNormal();
	const FVector Side = FVector::CrossProduct(Axis.Up, Direction).GetSafeNormal();
	const double Turn = UE_DOUBLE_TWO_PI * Distance / M_Screw.ForwardPerTurn + M_Spin;
	OutOuter = Side * -FMath::Sin(Turn) - FVector::CrossProduct(Direction, Side) * FMath::Cos(Turn);
	// Equally wide everywhere: a narrower turn at the ends would bend more than the joints can.
	return Axis.Position + OutOuter * M_Screw.Radius;
}

void FPDWormSolver::DrawScrew()
{
	using namespace PDWormDrawPrivate;
	const int32 NumSpine = M_Rig.Spine.Num();
	TArray<FVector> Outers;
	Outers.SetNum(NumSpine + 1);
	TArray<FVector>& Joints = M_Pose.Joints;
	Joints.SetNum(NumSpine + 1);
	// Every part turns where it is on the way, so it goes forward like a screw in wood and does not slip.
	double Distance = M_Trail.GetHead().Distance - ScrewSpare;
	FVector Unused;
	const FVector HeadDirection = (GetScrewPlace(Distance + 8.0, Unused) - GetScrewPlace(Distance - 8.0, Unused)).GetSafeNormal();
	Joints[NumSpine] = GetScrewPlace(Distance, Outers[NumSpine]);
	for (int32 Bone = NumSpine - 1; Bone >= 0; --Bone)
	{
		const double Reach = M_Rig.Lengths[Bone];
		double Far = Distance - Reach;
		double Near = Distance;
		for (int32 Halving = 0; Halving < NumHalvings; ++Halving)
		{
			const double Middle = 0.5 * (Far + Near);
			const double Away = FVector::Dist(GetScrewPlace(Middle, Unused), Joints[Bone + 1]);
			(Away > Reach ? Far : Near) = Middle;
		}
		Distance = 0.5 * (Far + Near);
		Joints[Bone] = Joints[Bone + 1] + (GetScrewPlace(Distance, Outers[Bone]) - Joints[Bone + 1]).GetSafeNormal() * Reach;
	}
	double ToHead = M_Rig.Length;
	for (int32 Joint = 0; Joint <= NumSpine; ++Joint)
	{
		// The thorns of the straight mesh stand on a line that winds round it; that line has to come outside.
		const FVector Forward = Joint < NumSpine ? (Joints[Joint + 1] - Joints[Joint]).GetSafeNormal() : HeadDirection;
		const double Outer = 0.5 * UE_DOUBLE_PI - M_Screw.OuterPerCm * ToHead;
		const FVector Square = (Outers[Joint] - Forward * FVector::DotProduct(Outers[Joint], Forward)).GetSafeNormal();
		Outers[Joint] = Square * FMath::Sin(Outer) + FVector::CrossProduct(Forward, Square) * FMath::Cos(Outer);
		ToHead -= Joint < NumSpine ? M_Rig.Lengths[Joint] : 0.0;
	}
	M_Pose.Turn(Outers, HeadDirection);
}

void FPDWormSolver::Swell(const double Seconds)
{
	using namespace PDWormDrawPrivate;
	M_Pulse += Seconds * (RestingPulse + PulsePerCm * M_HeadSpeed);
	const int32 NumJoints = M_Pose.Joints.Num();
	for (int32 Joint = 0; Joint + 1 < NumJoints; ++Joint)
	{
		const double Share = static_cast<double>(Joint) / (NumJoints - 1);
		const double Ends = FMath::SmoothStep(0.0, EndShare, Share) * FMath::SmoothStep(0.0, EndShare, 1.0 - Share);
		M_Pose.Swellings[Joint] = 1.0 + Swelling * Ends * FMath::Sin(UE_DOUBLE_TWO_PI * Joint / SwellingBones + M_Pulse);
	}
}

void FPDWormSolver::FindHoles(const double Seconds)
{
	M_Holes.Reset();
	for (int32 Joint = 1; Joint < M_Pose.Joints.Num(); ++Joint)
	{
		const FVector& Before = M_Pose.Joints[Joint - 1];
		const FVector& Here = M_Pose.Joints[Joint];
		if ((Before.Z < M_Ground) == (Here.Z < M_Ground))
		{
			continue;
		}
		const double Share = (M_Ground - Before.Z) / (Here.Z - Before.Z);
		const double Speed = Seconds > 0.0 && M_JointsBefore.Num() == M_Pose.Joints.Num()
			? FVector::Dist(M_JointsBefore[Joint], Here) / Seconds : 0.0;
		M_Holes.Add({FMath::Lerp(Before, Here, Share), M_Pose.Rotations[Joint - 1].GetForwardVector(), M_Rig.BodyRadius, Speed});
	}
}

void FPDWormSolver::DrawDead(const double Seconds)
{
	using namespace PDWormDrawPrivate;
	M_Fall.Update(M_Rig, bM_HasVehicle ? &M_Target : nullptr, M_Hull, Seconds);
	M_Fall.Draw(M_Pose);
	const double Sinking = bM_SinksAway ? FMath::Max(M_Fall.GetSeconds() - SinksAfter, 0.0) * SinkSpeed : 0.0;
	for (FVector& Joint : M_Pose.Joints)
	{
		Joint.Z -= Sinking;
	}
	M_Holes.Reset();
	M_HeadSpeed = 0.0;
}
