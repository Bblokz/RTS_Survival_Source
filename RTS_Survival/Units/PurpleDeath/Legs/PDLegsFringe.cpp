// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDLegsFringe.h"

#include "PDLegRig.h"
#include "PDLegsBody.h"
#include "PDLegsTuning.h"

namespace PDLegsFringePrivate
{
	// Share of a stroke in which the hair pushes back; it comes forward again quicker and lifted.
	constexpr double PushShare = 0.62;
	constexpr double LiftRadians = 0.42;
	constexpr double MostStrokesPerSecond = 3.6;
	constexpr double IdleStrokesPerSecond = 0.22;
	constexpr double IdleEffort = 0.2;
	constexpr double EffortEase = 4.0;
	constexpr double FullEffortSpeed = 60.0;
	constexpr double HairDisorder = 0.05;
	constexpr double ShortestHair = 10.0;

	constexpr double LooseFrequency = 1.9;
	constexpr double LooseDamping = 0.35;
	constexpr double AccelerationOfHalfLag = 900.0;
	constexpr double HeadLag = 0.2;
	constexpr double HeadLook = 0.06;
	constexpr double TailLag = 0.35;
	constexpr double TailWave = 0.1;
	constexpr double TailLift = 0.34;
	constexpr double SacBreath = 0.018;
	constexpr double SacBreathRate = 1.9;
	constexpr double SacSqueeze = 0.27;
	constexpr double SacBulge = 0.35;
	constexpr double SacEmpties = 0.12;
	constexpr double SacDead = 0.1;
	constexpr double TailWaveRate = 1.7;
	constexpr double TailWaveStep = 0.7;

	constexpr double RearUpEnd = 0.36;
	constexpr double HitShare = 0.5;
	constexpr double BiteEnd = 0.62;
	constexpr double JawsOpen = 0.42;
	constexpr double JawsShut = -0.07;
	constexpr double JawsIdle = 0.03;
	constexpr double HeadBack = 0.25;
	constexpr double HeadForward = 0.35;

	constexpr double LimpEase = 2.2;
	constexpr double JawsDead = 0.62;
	constexpr double LimpDisorder = 7.0;
	constexpr double LimpLean = 0.3;
	constexpr double SteepestLimp = 0.95;
}

void FPDLegsFringe::Init(const FPDLegRig& Rig, FPDLegsRandom& Random)
{
	*this = FPDLegsFringe();
	M_HairTurns.Init(FQuat::Identity, Rig.Fringe.Num());
	M_TailTurns.Init(FQuat::Identity, Rig.Tail.Num());
	for (int32 Hair = 0; Hair < Rig.Fringe.Num(); ++Hair)
	{
		M_HairOffsets.Add(PDLegsFringePrivate::HairDisorder * Random.GetSigned());
	}
	M_Strokes[0] = Random.Get01();
	M_Strokes[1] = Random.Get01();
	M_Clock = Random.GetBetween(0.0, 10.0);
	M_LimpLean = Random.GetSigned();
}

void FPDLegsFringe::UpdateStrokes(
	const FPDLegRig& Rig, const FPDLegsTuning& Tuning, const FPDFringeWish& Wish, const double Seconds)
{
	using namespace PDLegsFringePrivate;
	double HairLength[2] = {ShortestHair, ShortestHair};
	double SideOffset[2] = {0.0, 0.0};
	for (const FPDFringeHair& Hair : Rig.Fringe)
	{
		const int32 Side = Hair.bIsLeft ? 0 : 1;
		HairLength[Side] = FMath::Max(HairLength[Side], Hair.Length);
		SideOffset[Side] = FMath::Abs(Hair.RestLocation.Y) > FMath::Abs(SideOffset[Side])
			? Hair.RestLocation.Y : SideOffset[Side];
	}
	const double SwingSin = FMath::Sin(FMath::DegreesToRadians(FMath::Max(static_cast<double>(Tuning.FringeSwing), 5.0)));
	for (int32 Side = 0; Side < 2; ++Side)
	{
		// The tip of a pushing hair stands still on the ground: its side of the body moves over it.
		const double SideSpeed = Wish.Velocity.X - Wish.YawRate * SideOffset[Side];
		const double StrokeLength = 2.0 * HairLength[Side] * SwingSin / PushShare;
		double Strokes = FMath::Clamp(SideSpeed / StrokeLength, -MostStrokesPerSecond, MostStrokesPerSecond);
		const double Work = FMath::Clamp(FMath::Abs(SideSpeed) / FullEffortSpeed, 0.0, 1.0);
		Strokes += IdleStrokesPerSecond * (1.0 - Work);
		const double WantedEffort = Wish.bIsDead ? 0.0 : FMath::Lerp(IdleEffort, 1.0, Work);
		M_Effort[Side] += (WantedEffort - M_Effort[Side]) * (1.0 - FMath::Exp(-EffortEase * Seconds));
		M_Strokes[Side] = FMath::Frac(M_Strokes[Side] + Strokes * Seconds + 1.0);
	}
}

FQuat FPDLegsFringe::GetHairTurn(
	const double Stroke, const double Effort, const double SwingRadians, const bool bIsLeft) const
{
	using namespace PDLegsFringePrivate;
	const double Place = Stroke - FMath::FloorToDouble(Stroke);
	const bool bPushes = Place < PushShare;
	const double Back = bPushes ? Place / PushShare : 1.0 - FMath::SmoothStep(PushShare, 1.0, Place);
	const double Lift = bPushes ? 0.0 : FMath::Sin(UE_DOUBLE_PI * (Place - PushShare) / (1.0 - PushShare));
	const double SwingBack = (2.0 * Back - 1.0) * SwingRadians * Effort;
	const double Raise = Lift * LiftRadians * Effort * (bIsLeft ? -1.0 : 1.0);
	return FQuat(FVector::RightVector, SwingBack) * FQuat(FVector::ForwardVector, Raise);
}

FQuat FPDLegsFringe::GetLimpTurn(const FPDFringeHair& Hair, const double Disorder, const FPDBodyPose& Body) const
{
	using namespace PDLegsFringePrivate;
	// At rest the tip touches the ground. When the root comes down the hair has to give way outwards.
	const double Length = FMath::Max(Hair.Length, ShortestHair);
	const double RestSteep = FMath::Clamp(Hair.RestLocation.Z / Length, 0.0, SteepestLimp);
	const double Steep = FMath::Clamp(Body.ToComponent(Hair.RestLocation).Z / Length, -SteepestLimp, SteepestLimp);
	const double Roll = FMath::Asin(FMath::Clamp(Body.Rotation.RotateVector(FVector::RightVector).Z, -1.0, 1.0));
	const double Outwards = FMath::Acos(Steep) - FMath::Acos(RestSteep) + Roll * (Hair.bIsLeft ? 1.0 : -1.0);
	return FQuat(FVector::RightVector, LimpDisorder * Disorder + LimpLean * M_LimpLean) *
		FQuat(FVector::ForwardVector, Outwards * (Hair.bIsLeft ? -1.0 : 1.0));
}

double FPDLegsFringe::GetJawOpening(const FPDJaw& Jaw) const
{
	// The hinge lies square to the direction in which the jaw opens, so this is how much it opens downwards.
	const double Downwards = FMath::Max(Jaw.Hinge.Y, 0.0);
	return M_JawOpening * (1.0 - FMath::Min(1.2 * Downwards, 1.0) * M_Limp);
}

void FPDLegsFringe::UpdateLooseParts(const FPDFringeWish& Wish, const double Seconds)
{
	using namespace PDLegsFringePrivate;
	const auto GetLag = [](const double Acceleration)
	{
		return Acceleration / (FMath::Abs(Acceleration) + AccelerationOfHalfLag);
	};
	const double Life = Wish.bIsDead ? 0.0 : 1.0;
	M_Limp += Wish.bIsDead ? (1.0 - M_Limp) * (1.0 - FMath::Exp(-LimpEase * Seconds)) : 0.0;
	const double Rear = FMath::SmoothStep(0.0, RearUpEnd, Wish.LungeShare) -
		FMath::SmoothStep(RearUpEnd, HitShare, Wish.LungeShare);
	const double Bite = FMath::SmoothStep(RearUpEnd, HitShare, Wish.LungeShare) -
		FMath::SmoothStep(BiteEnd, 1.0, Wish.LungeShare);
	FVector HeadTarget(GetLag(Wish.Acceleration.Y), -GetLag(Wish.Acceleration.X), 0.0);
	HeadTarget *= HeadLag;
	HeadTarget += FVector(FMath::Sin(M_Clock * 0.7), FMath::Sin(M_Clock * 0.9 + 1.0),
		1.6 * FMath::Sin(M_Clock * 0.43) * FMath::Sin(M_Clock * 0.29)) * (HeadLook * Life);
	HeadTarget.Y += HeadForward * Bite - HeadBack * Rear;
	M_HeadLag.Update(Wish.bIsDead ? Wish.DeadHead : HeadTarget, LooseFrequency, LooseDamping, Seconds);
	const double HeadAngle = M_HeadLag.Value.Size();
	M_HeadTurn = HeadAngle > UE_DOUBLE_SMALL_NUMBER ? FQuat(M_HeadLag.Value / HeadAngle, HeadAngle) : FQuat::Identity;

	M_TailLag.Update(FVector(0.0, TailLift * Wish.TailUp * Life, FMath::Clamp(Wish.YawRate, -1.0, 1.0) * TailLag),
		LooseFrequency, LooseDamping, Seconds);
	for (int32 Bone = 0; Bone < M_TailTurns.Num(); ++Bone)
	{
		const double Wave = TailWave * Life * FMath::Sin(M_Clock * TailWaveRate - Bone * TailWaveStep);
		M_TailTurns[Bone] = FQuat(FVector::RightVector, M_TailLag.Value.Y / M_TailTurns.Num()) *
			FQuat(FVector::UpVector, M_TailLag.Value.Z / M_TailTurns.Num() + Wave);
	}
	UpdateSac(Wish);
	M_JawOpening = JawsIdle * Life * FMath::Sin(M_Clock * 1.1) + JawsOpen * Rear + JawsShut * Bite + JawsDead * M_Limp;
}

void FPDLegsFringe::Update(
	const FPDLegRig& Rig, const FPDLegsTuning& Tuning, const FPDFringeWish& Wish, const double Seconds)
{
	M_Clock += Seconds;
	UpdateLooseParts(Wish, Seconds);
	if (Rig.Fringe.IsEmpty())
	{
		return;
	}
	UpdateStrokes(Rig, Tuning, Wish, Seconds);
	const double SwingRadians = FMath::DegreesToRadians(Tuning.FringeSwing);
	for (int32 Index = 0; Index < Rig.Fringe.Num(); ++Index)
	{
		const FPDFringeHair& Hair = Rig.Fringe[Index];
		const int32 Side = Hair.bIsLeft ? 0 : 1;
		const double Stroke = M_Strokes[Side] - Tuning.FringeWaves * Hair.Along + M_HairOffsets[Index];
		M_HairTurns[Index] = GetHairTurn(Stroke, M_Effort[Side], SwingRadians, Hair.bIsLeft);
		if (M_Limp > 0.0)
		{
			M_HairTurns[Index] = FQuat::Slerp(
				M_HairTurns[Index], GetLimpTurn(Hair, M_HairOffsets[Index], Wish.Body), M_Limp);
		}
	}
}

void FPDLegsFringe::UpdateSac(const FPDFringeWish& Wish)
{
	using namespace PDLegsFringePrivate;
	const double Breath = SacBreath * (1.0 - M_Limp) * FMath::Sin(M_Clock * SacBreathRate);
	const double Length = 1.0 + Breath - SacSqueeze * Wish.Squeeze - SacDead * M_Limp;
	// Its skin gives sideways, but less than it would without losing what is inside.
	const double Width = 1.0 + SacBulge * (1.0 - Length) - SacEmpties * Wish.Squeeze;
	M_SacScale = FVector(Length, Width, Width);
}
