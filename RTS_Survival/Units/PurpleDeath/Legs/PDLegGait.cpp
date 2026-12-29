// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDLegGait.h"

#include "PDLegRig.h"
#include "PDLegsTuning.h"

namespace PDLegGaitPrivate
{
	constexpr double Gravity = 980.0;
	// A sprawling creature strides like an upright one whose hips are this share of its leg length above the ground.
	constexpr double StandingHeight = 0.35;
	// Relative stride of walking and running animals: 2.3 * (speed^2 / (gravity * hip height)) ^ 0.3.
	constexpr double StrideFactor = 2.3;
	constexpr double StridePower = 0.3;
	constexpr double RunFroude = 3.0;
	constexpr double SlowestSpeed = 1.0;
	constexpr double ShortestSwingSeconds = 0.085;
	// Longest time in the air of a leg of one metre; longer legs swing slower, like pendulums.
	constexpr double LongestSwingPerRootMetre = 0.25;
	constexpr double CentimetresPerMetre = 100.0;
	constexpr double CadenceVariation = 0.07;
	// The rest is kept for uneven ground and the movement of the body.
	constexpr double ReachWhileWalking = 0.84;
	constexpr double ShortestHalfStride = 0.05;
	// Legs that step together do not lift in the same instant.
	constexpr double GroupStagger = 0.025;
	constexpr double ForwardWave = 0.06;
	// Below this share of the running speed a creature with four legs lifts them one by one.
	constexpr double OneByOneSpeed = 0.35;
	// Share of the cycle that a leg is in the air, standing start and full run.
	constexpr double SlowGroupSwing = 0.34;
	constexpr double FastGroupSwing = 0.45;
	constexpr double SlowOddSwing = 0.27;
	constexpr double FastOddSwing = 0.36;
	constexpr double CrawlSwing = 0.21;
	// Four legs one by one: hind left, front left, hind right, front right, as every walking quadruped.
	constexpr double CrawlPhases[4] = {0.0, 0.25, 0.75, 0.5};
}

double FPDLegsRandom::Get01()
{
	State ^= State << 13;
	State ^= State >> 17;
	State ^= State << 5;
	return (State & 0xFFFFFF) / static_cast<double>(0x1000000);
}

void FPDSpring::Update(const FVector& Target, const double Frequency, const double Damping, const double Seconds)
{
	const double Omega = UE_DOUBLE_TWO_PI * Frequency;
	const double Decay = FMath::Exp(-Damping * Omega * Seconds);
	const FVector Offset = Value - Target;
	const double DampedOmega = Omega * FMath::Sqrt(FMath::Max(1.0 - Damping * Damping, UE_DOUBLE_KINDA_SMALL_NUMBER));
	double SwingSin;
	double SwingCos;
	FMath::SinCos(&SwingSin, &SwingCos, DampedOmega * Seconds);
	const FVector Push = (Speed + Offset * (Damping * Omega)) / DampedOmega;
	const FVector NewOffset = (Offset * SwingCos + Push * SwingSin) * Decay;
	Speed = (Push * SwingCos - Offset * SwingSin) * (DampedOmega * Decay) - NewOffset * (Damping * Omega);
	Value = Target + NewOffset;
}

void FPDSpring::Snap(const FVector& Target)
{
	Value = Target;
	Speed = FVector::ZeroVector;
}

void FPDLegGait::Init(
	const FPDLegRig& Rig, const double InLegLength, const FPDLegsTuning& Tuning, FPDLegsRandom& Random)
{
	using namespace PDLegGaitPrivate;
	M_NumLegs = Rig.Legs.Num();
	M_LegLength = InLegLength;
	const double OwnStride = 1.0 + CadenceVariation * Tuning.Variation * Random.GetSigned();
	M_StrideScale = Tuning.StrideScale * OwnStride;
	// Also at full speed, where the reach of the legs sets the stride, a pack does not run in step.
	M_LongestHalfStride = InLegLength * FMath::Min(Tuning.MaxHalfStride * OwnStride, GetHalfStrideInReach(Rig));
	M_RunSpeed = FMath::Sqrt(RunFroude * Gravity * StandingHeight * InLegLength);
	M_LongestSwing = LongestSwingPerRootMetre * FMath::Sqrt(InLegLength / CentimetresPerMetre);
	M_Stagger.Reset();
	for (const FPDLeg& Leg : Rig.Legs)
	{
		// Within a group the hind legs start and the front legs follow, like a wave that runs forward.
		const double Forward = (Leg.GetRestTip().X - Rig.HipCentre.X) / Rig.Size;
		M_Stagger.Add(ForwardWave * Forward + GroupStagger * Tuning.Variation * Random.GetSigned());
	}
}

double FPDLegGait::GetHalfStrideInReach(const FPDLegRig& Rig)
{
	using namespace PDLegGaitPrivate;
	double Shortest = MAX_dbl;
	for (const FPDLeg& Leg : Rig.Legs)
	{
		const FVector ToClaw = Leg.GetRestTip() - Leg.GetHip();
		const double Furthest = FMath::Sqrt(FMath::Max(
			FMath::Square(ReachWhileWalking * Leg.Length) - FMath::Square(ToClaw.Z), 0.0));
		Shortest = FMath::Min(Shortest, Furthest - ToClaw.Size2D());
	}
	return FMath::Max(Shortest / Rig.Size, ShortestHalfStride);
}

bool FPDLegGait::GetGoesOneByOne(const double Speed) const
{
	return M_NumLegs % 2 == 1 || (M_NumLegs == 4 && Speed < PDLegGaitPrivate::OneByOneSpeed * M_RunSpeed);
}

double FPDLegGait::GetSwingShare(const double Speed) const
{
	using namespace PDLegGaitPrivate;
	const double Run = FMath::Clamp(Speed / M_RunSpeed, 0.0, 1.0);
	if (not GetGoesOneByOne(Speed))
	{
		return FMath::Lerp(SlowGroupSwing, FastGroupSwing, Run);
	}
	return M_NumLegs == 4 ? CrawlSwing : FMath::Lerp(SlowOddSwing, FastOddSwing, Run);
}

FPDGaitTiming FPDLegGait::GetTiming(const double Speed) const
{
	using namespace PDLegGaitPrivate;
	const double UsedSpeed = FMath::Max(Speed, SlowestSpeed);
	const double Height = StandingHeight * M_LegLength;
	const double Froude = UsedSpeed * UsedSpeed / (Gravity * Height);
	const double SwingShare = GetSwingShare(Speed);
	const double LongestStride = 2.0 * M_LongestHalfStride / (1.0 - SwingShare);
	const double Stride = FMath::Min(
		StrideFactor * Height * FMath::Pow(Froude, StridePower) * M_StrideScale, LongestStride);
	FPDGaitTiming Timing;
	Timing.CycleSeconds = FMath::Max(Stride / UsedSpeed, ShortestSwingSeconds / SwingShare);
	Timing.SwingSeconds = FMath::Min(Timing.CycleSeconds * SwingShare, M_LongestSwing);
	Timing.StanceSeconds = Timing.CycleSeconds - Timing.SwingSeconds;
	return Timing;
}

double FPDLegGait::GetPhase(const int32 Leg, const double Speed) const
{
	double Phase = 0.0;
	if (not GetGoesOneByOne(Speed))
	{
		Phase = Leg % 2 == 0 ? 0.0 : 0.5;
	}
	else if (M_NumLegs == 4)
	{
		Phase = PDLegGaitPrivate::CrawlPhases[Leg];
	}
	else
	{
		// Every second leg around the body, so the next one to lift is never beside the last one.
		Phase = static_cast<double>((Leg * ((M_NumLegs + 1) / 2)) % M_NumLegs) / M_NumLegs;
	}
	return FMath::Frac(Phase + M_Stagger[Leg] + 1.0);
}
