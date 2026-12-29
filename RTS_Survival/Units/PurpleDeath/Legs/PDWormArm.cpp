// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDWormArm.h"

namespace PDWormArmPrivate
{
	constexpr int32 NumBendPoints = 40;
	constexpr int32 NumArmPoints = 48;
	// How far a bend may run straight on at its ends, as a share of the distance.
	constexpr int32 NumRunTrials = 9;
	constexpr double FirstRun = 0.7;
	constexpr double RunStep = 0.2;
	constexpr double ShortestRun = 0.5;
	constexpr double LongestRun = 3.0;
	constexpr double RunTrial = 0.05;
	constexpr double RunSpeed = 5.0;
	constexpr int32 NumTrialPoints = 20;
	// A longer way is only worth it when it takes this much off the bend.
	constexpr double RunCost = 0.05;
	constexpr double ArmBend = 0.37;
	constexpr int32 NumSoftenings = 60;

	constexpr double HeightOfLength = 0.28;
	constexpr double HeightOfRadius = 6.2;
	constexpr double ReachOfHeight = 0.6;
	constexpr double StrikeOfLength = 0.4;
	constexpr double UsualLength = 1400.0;

	constexpr double RestFrequency = 0.55;
	constexpr double RestDamping = 0.75;
	constexpr double DrawFrequency = 1.5;
	constexpr double DrawDamping = 0.95;
	constexpr double BiteFrequency = 3.0;
	constexpr double LagFrequency = 1.3;
	constexpr double LagDamping = 0.45;
	constexpr double LagSeconds = 0.11;
	constexpr double LagOfLength = 0.07;

	constexpr double SwayAngle = 0.13;
	constexpr double SwayHeight = 0.045;
	constexpr double SwayReach = 0.10;

	// The parts of a strike: it draws back, dashes, stays with its jaws in the target, and comes back.
	constexpr double DrawnShare = 0.23;
	constexpr double StaysShare = 0.60;
	constexpr double DrawnHeight = 1.16;
	constexpr double DrawnPitch = 0.05;
	constexpr double DashPower = 1.6;
	constexpr double SteepestStrike = 0.95;
}

void FPDWormCourse::Start(const FVector& From, const double Speed)
{
	M_Points.Reset();
	M_Points.Add(From);
	M_Next = 1;
	M_Rest = 0.0;
	M_Way = 0.0;
	M_Length = 0.0;
	M_Speed = Speed;
}

FVector FPDWormCourse::GetBend(
	const FVector& From, const FVector& FromPull, const FVector& To, const FVector& ToPull, const double Share)
{
	const double Rest = 1.0 - Share;
	return From * (Rest * Rest * (1.0 + 2.0 * Share)) + To * (Share * Share * (3.0 - 2.0 * Share)) +
		FromPull * (Rest * Rest * Share) - ToPull * (Share * Share * Rest);
}

double FPDWormCourse::GetSharpness(const FVector& Between, const FVector& FromPull, const FVector& ToPull)
{
	using namespace PDWormArmPrivate;
	const double Distance = FMath::Max(Between.Size(), 1.0);
	double Sharpest = 0.0;
	for (int32 Index = 0; Index <= NumTrialPoints; ++Index)
	{
		const double Share = static_cast<double>(Index) / NumTrialPoints;
		const FVector Pace = Between * (6.0 * Share * (1.0 - Share)) + FromPull * ((1.0 - Share) * (1.0 - 3.0 * Share)) +
			ToPull * (Share * (3.0 * Share - 2.0));
		const FVector Turn = Between * (6.0 - 12.0 * Share) + FromPull * (6.0 * Share - 4.0) + ToPull * (6.0 * Share - 2.0);
		const double Speed = FMath::Max(Pace.Size(), 0.1 * Distance);
		Sharpest = FMath::Max(Sharpest, FVector::CrossProduct(Pace, Turn).Size() / (Speed * Speed * Speed));
	}
	return Sharpest * Distance;
}

double FPDWormCourse::FindWidest(const FVector& Between, const FVector& Direction, const FVector& EndDirection, FVector& OutFromPull,
	FVector& OutToPull)
{
	using namespace PDWormArmPrivate;
	const double Distance = FMath::Max(Between.Size(), 1.0);
	double Best = TNumericLimits<double>::Max();
	double Sharpest = 0.0;
	for (int32 Trial = 0; Trial < NumRunTrials * NumRunTrials; ++Trial)
	{
		const double FromRun = FirstRun + RunStep * (Trial % NumRunTrials);
		const double ToRun = FirstRun + RunStep * (Trial / NumRunTrials);
		const FVector FromPull = Direction * (FromRun * Distance);
		const FVector ToPull = EndDirection * (ToRun * Distance);
		const double Sharpness = GetSharpness(Between, FromPull, ToPull);
		if (Sharpness + RunCost * (FromRun + ToRun) < Best)
		{
			Best = Sharpness + RunCost * (FromRun + ToRun);
			Sharpest = Sharpness;
			OutFromPull = FromPull;
			OutToPull = ToPull;
		}
	}
	return Sharpest / Distance;
}

void FPDWormCourse::AddBend(const FVector& Direction, const FVector& To, const FVector& EndDirection)
{
	using namespace PDWormArmPrivate;
	const FVector From = M_Points.Last();
	FVector FromPull;
	FVector ToPull;
	FindWidest(To - From, Direction, EndDirection, FromPull, ToPull);
	TArray<FVector> Bend;
	for (int32 Index = 1; Index <= NumBendPoints; ++Index)
	{
		Bend.Add(GetBend(From, FromPull, To, ToPull, static_cast<double>(Index) / NumBendPoints));
	}
	AddPoints(Bend);
}

void FPDWormCourse::AddPoints(const TArray<FVector>& Points)
{
	for (const FVector& Point : Points)
	{
		M_Length += FVector::Dist(M_Points.Last(), Point);
		M_Points.Add(Point);
	}
}

FVector FPDWormCourse::Advance(const double WantedSpeed, const double Acceleration, const double Seconds)
{
	M_Speed = FMath::Clamp(WantedSpeed, M_Speed - Acceleration * Seconds, M_Speed + Acceleration * Seconds);
	M_Way += M_Speed * Seconds;
	M_Rest += M_Speed * Seconds;
	while (M_Next < M_Points.Num() && M_Rest >= FVector::Dist(M_Points[M_Next - 1], M_Points[M_Next]))
	{
		M_Rest -= FVector::Dist(M_Points[M_Next - 1], M_Points[M_Next]);
		++M_Next;
	}
	if (M_Next >= M_Points.Num())
	{
		M_Way = FMath::Max(M_Way, M_Length);
		return M_Points.Last();
	}
	const FVector Onward = (M_Points[M_Next] - M_Points[M_Next - 1]).GetSafeNormal();
	return M_Points[M_Next - 1] + Onward * M_Rest;
}

FVector FPDWormCourse::GetEndDirection() const
{
	return M_Points.Num() < 2 ? FVector::ForwardVector : (M_Points.Last() - M_Points[M_Points.Num() - 2]).GetSafeNormal();
}

void FPDWormArm::Init(const FPDWormRig& Rig, const uint32 Seed)
{
	using namespace PDWormArmPrivate;
	M_OwnStance.Height = FMath::Min(HeightOfLength * Rig.Length, HeightOfRadius * Rig.BodyRadius);
	M_OwnStance.Reach = ReachOfHeight * M_OwnStance.Height;
	M_Stance = M_OwnStance;
	M_HeadLength = Rig.HeadLength;
	M_Curvature = ArmBend / Rig.GetLongestBone();
	M_LongestStrike = StrikeOfLength * Rig.Length;
	M_Tempo = FMath::Sqrt(UsualLength / FMath::Max(Rig.Length, 1.0));
	M_Phase = 1.7 * (Seed % 97);
}

void FPDWormArm::Start(const FPDWormPoint& Hole, const FVector& Direction, const double Speed, const FVector& Look)
{
	MoveHole(Hole, Direction);
	// It goes on in the direction that it came from, and only then turns to what it looks at.
	const FVector ToLook = Look - Hole.Position;
	const FVector& Aim = Direction.Size2D() > 0.1 ? Direction : ToLook;
	M_Tip.Snap(FVector(FMath::Atan2(Aim.Y, Aim.X), 0.0, 0.0));
	M_Tip.Speed = FVector(0.0, Direction.Size2D(), Direction.Z) * Speed;
	M_Head.Snap(FVector(FMath::Asin(FMath::Clamp(Direction.Z, -1.0, 1.0)), 0.0, 0.0));
	M_Lag.Snap(FVector::ZeroVector);
	M_TipDirection = Direction;
	M_TipVelocity = Direction * Speed;
	M_HoleRun = 1.2;
	M_TipRun = 1.2;
	M_StrikeSeconds = 0.0;
	bM_Bites = false;
	M_Points.Init(Hole, PDWormArmPrivate::NumArmPoints + 1);
}

void FPDWormArm::MoveHole(const FPDWormPoint& Hole, const FVector& Direction)
{
	M_Hole = Hole;
	M_HoleDirection = Direction;
}

double FPDWormArm::GetNearAngle(const double Angle) const
{
	const double Off = Angle - M_Tip.Value.X;
	return M_Tip.Value.X + Off - UE_DOUBLE_TWO_PI * FMath::FloorToDouble(Off / UE_DOUBLE_TWO_PI + 0.5);
}

FVector FPDWormArm::GetTipFor(const FVector& Mouth, FVector& OutHead) const
{
	using namespace PDWormArmPrivate;
	const FVector ToMouth = Mouth - M_Hole.Position;
	const FVector Flat = FVector(ToMouth.X, ToMouth.Y, 0.0).GetSafeNormal();
	// It strikes down from the place where it stands.
	const double Down = M_Stance.Height * DrawnHeight - ToMouth.Z;
	const double Along = FMath::Max(ToMouth.Size2D() - M_Stance.Reach * M_Stance.DrawnReach, 1.0);
	const double Pitch = M_Stance.StrikePitch != 0.0 ? M_Stance.StrikePitch
		: -FMath::Clamp(FMath::Atan2(Down, Along), -SteepestStrike, SteepestStrike);
	const FVector Turned = FQuat(FVector::UpVector, M_Stance.StrikeTurn).RotateVector(Flat);
	const FVector Direction = Turned * FMath::Cos(Pitch) + FVector::UpVector * FMath::Sin(Pitch);
	const FVector Joint = ToMouth - Direction * M_HeadLength;
	const bool bIsAhead = FVector::DotProduct(Joint, Flat) > 0.0;
	const FVector& Aim = bIsAhead ? Joint : Flat;
	const double Reach = bIsAhead ? FMath::Min(Joint.Size2D(), M_LongestStrike) : 0.0;
	// The head is turned against the line from the hole to its joint, not to the mouth.
	const double Aside = FMath::Atan2(FVector::CrossProduct(Aim, Turned).Z, Aim.X * Turned.X + Aim.Y * Turned.Y);
	OutHead = FVector(Pitch, Aside, 0.0);
	return FVector(GetNearAngle(FMath::Atan2(Aim.Y, Aim.X)), Reach, Joint.Z);
}

void FPDWormArm::Strike(const FVector& Target, const double Seconds)
{
	M_Target = Target;
	M_StrikeSeconds = FMath::Max(Seconds, 0.2);
	M_StruckFor = 0.0;
	bM_IsDashing = false;
	bM_Bites = false;
}

void FPDWormArm::Bite(const FVector& Place)
{
	M_Target = Place;
	bM_Bites = true;
}

double FPDWormArm::GetPitchHere(const double Wanted) const
{
	constexpr double BendsFrom = 0.25;
	constexpr double BentAt = 0.95;
	const double AtHole = FMath::Asin(FMath::Clamp(M_HoleDirection.Z, -1.0, 1.0));
	return FMath::Lerp(AtHole, Wanted, FMath::SmoothStep(BendsFrom, BentAt, M_Tip.Value.Z / FMath::Max(M_Stance.Height, 1.0)));
}

void FPDWormArm::Rest(const FVector& Look, const double Seconds)
{
	using namespace PDWormArmPrivate;
	const FVector ToLook = Look - M_Hole.Position;
	const double Turn = M_Tempo * M_Time + M_Phase;
	const double Slow = FMath::Sin(0.31 * UE_DOUBLE_TWO_PI * Turn) * M_Stance.Sway;
	const double Fast = FMath::Sin(0.53 * UE_DOUBLE_TWO_PI * Turn + 1.0) * M_Stance.Sway;
	const FVector Wanted(GetNearAngle(FMath::Atan2(ToLook.Y, ToLook.X)) + SwayAngle * (Slow + 0.4 * Fast),
		M_Stance.Reach * (1.0 + SwayReach * Fast), M_Stance.Height * (1.0 + SwayHeight * (Fast - 0.6 * Slow)));
	M_Tip.Update(Wanted, RestFrequency * M_Tempo, RestDamping, Seconds);
	// The head looks at it with less sway than the neck has.
	const FVector Head(GetPitchHere(M_Stance.Pitch + 0.08 * Slow), M_Stance.Turn - 0.7 * SwayAngle * Slow, 0.0);
	M_Head.Update(Head, 1.6 * RestFrequency * M_Tempo, RestDamping, Seconds);
}

void FPDWormArm::StrikeOn(const FVector& Look, const double Seconds)
{
	using namespace PDWormArmPrivate;
	M_StruckFor += Seconds;
	const double Share = M_StruckFor / M_StrikeSeconds;
	FVector HitHead;
	const FVector Hit = GetTipFor(M_Target, HitHead);
	if (Share < DrawnShare)
	{
		const double Frequency = DrawFrequency / FMath::Max(M_StrikeSeconds * DrawnShare * 1.6, 0.2);
		M_Tip.Update(FVector(Hit.X, M_Stance.Reach * M_Stance.DrawnReach, M_Stance.Height * DrawnHeight), Frequency, DrawDamping, Seconds);
		M_Head.Update(FVector(DrawnPitch + 0.6 * M_Stance.Pitch, M_Stance.Turn, 0.0), Frequency, DrawDamping, Seconds);
		M_StrikesFrom = M_Tip.Value;
		M_HeadFrom = M_Head.Value;
		return;
	}
	if (Share < HitShare)
	{
		const double Before = FMath::Clamp((Share - DrawnShare) / (HitShare - DrawnShare), 0.0, 1.0);
		const double Dash = FMath::Pow(Before, DashPower);
		const FVector Last = M_Tip.Value;
		M_Tip.Value = FVector(FMath::Lerp(M_StrikesFrom.X, Hit.X, FMath::SmoothStep(0.0, 1.0, Before)),
			FMath::Lerp(M_StrikesFrom.Y, Hit.Y, Dash), FMath::Lerp(M_StrikesFrom.Z, Hit.Z, Dash));
		M_Tip.Speed = (M_Tip.Value - Last) / Seconds;
		M_Head.Snap(FMath::Lerp(M_HeadFrom, HitHead, FMath::Sqrt(Before)));
		bM_IsDashing = true;
		return;
	}
	if (bM_IsDashing)
	{
		// The target stops it.
		bM_IsDashing = false;
		M_Tip.Snap(Hit);
		M_Head.Snap(HitHead);
	}
	if (Share < StaysShare)
	{
		M_Tip.Update(Hit, BiteFrequency, 1.0, Seconds);
		M_Head.Update(HitHead, BiteFrequency, 1.0, Seconds);
		return;
	}
	Rest(Look, Seconds);
	M_StrikeSeconds = Share >= 1.0 ? 0.0 : M_StrikeSeconds;
}

void FPDWormArm::Update(const FVector& Look, const double Seconds)
{
	using namespace PDWormArmPrivate;
	M_Time += Seconds;
	if (bM_Bites)
	{
		FVector HitHead;
		const FVector Hold = GetTipFor(M_Target, HitHead);
		M_Tip.Update(Hold, BiteFrequency, 1.0, Seconds);
		M_Head.Update(HitHead, BiteFrequency, 1.0, Seconds);
	}
	else if (GetIsStriking())
	{
		StrikeOn(Look, Seconds);
	}
	else
	{
		Rest(Look, Seconds);
	}
	MakePoints(Seconds);
}

FVector FPDWormArm::GetTipPlace() const
{
	const FVector& Tip = M_Tip.Value;
	return M_Hole.Position + FVector(FMath::Cos(Tip.X) * Tip.Y, FMath::Sin(Tip.X) * Tip.Y, Tip.Z);
}

void FPDWormArm::MakePoints(const double Seconds)
{
	using namespace PDWormArmPrivate;
	const FVector Before = GetTip();
	const FVector Tip = GetTipPlace();
	M_TipVelocity = Seconds > 0.0 ? (Tip - Before) / Seconds : M_TipVelocity;
	const double Angle = M_Tip.Value.X + M_Head.Value.Y;
	const double Pitch = M_Head.Value.X;
	M_TipDirection = FVector(FMath::Cos(Angle) * FMath::Cos(Pitch), FMath::Sin(Angle) * FMath::Cos(Pitch), FMath::Sin(Pitch));
	M_Lag.Update((M_TipVelocity * -LagSeconds).GetClampedToMaxSize(LagOfLength * M_LongestStrike / StrikeOfLength),
		LagFrequency * M_Tempo, LagDamping, Seconds);

	const double Distance = FVector::Dist(M_Hole.Position, Tip);
	const double LagShare = FMath::Min(Distance / FMath::Max(M_Stance.Height, 1.0), 1.0);
	EaseBends(Tip, Seconds);
	const FVector FromHole = M_HoleDirection * (M_HoleRun * Distance);
	const FVector ToTip = M_TipDirection * (M_TipRun * Distance);
	M_Points.SetNum(NumArmPoints + 1);
	M_Points[0] = M_Hole;
	for (int32 Index = 1; Index <= NumArmPoints; ++Index)
	{
		const double Share = static_cast<double>(Index) / NumArmPoints;
		const double Middle = 16.0 * FMath::Square(Share * (1.0 - Share));
		M_Points[Index].Position = FPDWormCourse::GetBend(M_Hole.Position, FromHole, Tip, ToTip, Share) +
			M_Lag.Value * (Middle * LagShare);
	}
	Soften();
	FVector Last = M_HoleDirection;
	for (int32 Index = 1; Index <= NumArmPoints; ++Index)
	{
		const FVector Place = M_Points[Index].Position;
		const double Way = FVector::Dist(M_Points[Index - 1].Position, Place);
		Last = Way > UE_DOUBLE_KINDA_SMALL_NUMBER ? (Place - M_Points[Index - 1].Position) / Way : Last;
		M_Points[Index] = {Place, FPDWormTrail::CarryUp(M_Points[Index - 1].Up, Last, Way), M_Points[Index - 1].Distance + Way};
	}
}

double FPDWormArm::GetSharpness(const FVector& Tip, const double HoleRun, const double TipRun) const
{
	const FVector Between = Tip - M_Hole.Position;
	const double Distance = FMath::Max(Between.Size(), 1.0);
	return FPDWormCourse::GetSharpness(Between, M_HoleDirection * (HoleRun * Distance), M_TipDirection * (TipRun * Distance)) +
		PDWormArmPrivate::RunCost * (HoleRun + TipRun);
}

void FPDWormArm::EaseBends(const FVector& Tip, const double Seconds)
{
	using namespace PDWormArmPrivate;
	const double Change = FMath::Min(RunSpeed * Seconds, 2.0 * RunTrial);
	const double HoleGain = GetSharpness(Tip, M_HoleRun - RunTrial, M_TipRun) - GetSharpness(Tip, M_HoleRun + RunTrial, M_TipRun);
	const double TipGain = GetSharpness(Tip, M_HoleRun, M_TipRun - RunTrial) - GetSharpness(Tip, M_HoleRun, M_TipRun + RunTrial);
	const double Steepest = FMath::Max(FMath::Max(FMath::Abs(HoleGain), FMath::Abs(TipGain)), 0.15);
	M_HoleRun = FMath::Clamp(M_HoleRun + Change * HoleGain / Steepest, ShortestRun, LongestRun);
	M_TipRun = FMath::Clamp(M_TipRun + Change * TipGain / Steepest, ShortestRun, LongestRun);
}

void FPDWormArm::Soften()
{
	using namespace PDWormArmPrivate;
	for (int32 Round = 0; Round < NumSoftenings; ++Round)
	{
		double Moved = 0.0;
		for (int32 Index = 1; Index < NumArmPoints; ++Index)
		{
			const FVector& Before = M_Points[Index - 1].Position;
			const FVector& After = M_Points[Index + 1].Position;
			const FVector ToMiddle = (Before + After) * 0.5 - M_Points[Index].Position;
			const double Bulge = ToMiddle.Size();
			const double Most = 0.125 * M_Curvature * FVector::DistSquared(Before, After);
			if (Bulge > Most)
			{
				const FVector Change = ToMiddle * ((Bulge - Most) / Bulge);
				M_Points[Index].Position += Change;
				Moved = FMath::Max(Moved, Bulge - Most);
			}
		}
		if (Moved < 0.05)
		{
			return;
		}
	}
}

double FPDWormArm::GetJaws() const
{
	using namespace PDWormArmPrivate;
	if (bM_Bites)
	{
		return 0.35;
	}
	const double Share = GetStrikeShare();
	if (not GetIsStriking() || Share > HitShare)
	{
		return Share > HitShare && Share < StaysShare ? 0.1 : 0.12 + 0.06 * FMath::Sin(2.4 * M_Tempo * M_Time + M_Phase);
	}
	return FMath::SmoothStep(0.0, 1.0, FMath::Min(Share / DrawnShare, 1.0));
}

double FPDWormArm::GetStylet() const
{
	using namespace PDWormArmPrivate;
	constexpr double StabShare = 0.05;
	const double Share = GetStrikeShare();
	return FMath::SmoothStep(HitShare - StabShare, HitShare, Share) *
		(1.0 - FMath::SmoothStep(StaysShare - StabShare, StaysShare + StabShare, Share));
}
