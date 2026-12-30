// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDHornBowMotion.h"

namespace PDHornBowMotionPrivate
{
	// The cords are back at rest this soon after the shot, then swing past it and settle.
	constexpr float SnapSeconds = 0.05f;
	constexpr float SettledSeconds = 0.8f;
	constexpr float SwingPast = 0.26f;
	constexpr float SwingSeconds = 0.2f;
	constexpr float SwingFade = 0.1f;

	// The beam dips with the shot and then rears up.
	constexpr float DipDegrees = 3.5f;
	constexpr float DipSeconds = 0.12f;
	constexpr float RearDegrees = 3.f;
	constexpr float RearSeconds = 0.4f;

	constexpr float ShakesPerSecond = 13.f;
	constexpr float ShakeFade = 0.14f;

	// The bow breathes with the Kiln below it.
	constexpr double BreathSeconds = 5.3;
	constexpr float BreathDraw = 0.012f;

	constexpr float ChargeFadeSeconds = 0.18f;
	constexpr float BudFadeSeconds = 0.5f;
	constexpr double BudPulseSeconds = 1.6;

	float GetEased(const float Share)
	{
		return FMath::SmoothStep(0.f, 1.f, Share);
	}
}

void FPDHornBowMotion::Shoot(const float RegrowSeconds)
{
	M_DrawAtShot = PDHornBowMotionPrivate::GetEased(M_DrawShare);
	M_DrawShare = 0.f;
	M_SecondsSinceShot = 0.f;
	M_Growth = 0.f;
	M_RegrowSeconds = FMath::Max(RegrowSeconds, 0.1f);
}

void FPDHornBowMotion::Advance(const float DeltaSeconds, const bool bWantsToDraw, const FPDHornBowSettings& Settings)
{
	M_Seconds += DeltaSeconds;
	M_SecondsSinceShot = FMath::Min(M_SecondsSinceShot + DeltaSeconds, LongAgo);
	M_Emerged = FMath::Min(M_Emerged + DeltaSeconds / Settings.EmergeSeconds, 1.f);
	AdvanceDroop(DeltaSeconds, Settings);
	if (GetIsAwake())
	{
		M_Growth = FMath::Min(M_Growth + DeltaSeconds / M_RegrowSeconds, 1.f);
	}
	const bool bDraws = bWantsToDraw && GetIsAwake() && GetHasSpine();
	M_DrawShare = FMath::Clamp(M_DrawShare + (bDraws ? DeltaSeconds / Settings.DrawSeconds : -DeltaSeconds / Settings.RelaxSeconds),
	                           0.f, 1.f);
	AdvanceLights(DeltaSeconds);
}

void FPDHornBowMotion::AdvanceDroop(const float DeltaSeconds, const FPDHornBowSettings& Settings)
{
	if (bM_IsFalling)
	{
		M_Droop = FMath::Min(M_Droop + DeltaSeconds * FallenDroop / Settings.FallSeconds, FallenDroop);
		return;
	}
	M_Droop = FMath::Clamp(M_Droop + (bM_IsAsleep ? DeltaSeconds / Settings.SleepSeconds : -DeltaSeconds / Settings.WakeSeconds),
	                       0.f, 1.f);
}

void FPDHornBowMotion::AdvanceLights(const float DeltaSeconds)
{
	using namespace PDHornBowMotionPrivate;
	// The light climbs with the draw and goes out quickly, also after a shot.
	const float WantedCharge = GetEased(M_DrawShare);
	M_Charge = FMath::Max(WantedCharge, M_Charge - DeltaSeconds / ChargeFadeSeconds);
	const float WantedBud = GetHasSpine() || not GetIsAwake() ? 0.f : 1.f;
	M_Bud = FMath::FInterpConstantTo(M_Bud, WantedBud, DeltaSeconds, 1.f / BudFadeSeconds);
}

float FPDHornBowMotion::GetDrawAfterShot() const
{
	using namespace PDHornBowMotionPrivate;
	if (M_SecondsSinceShot >= SettledSeconds)
	{
		return 0.f;
	}
	if (M_SecondsSinceShot < SnapSeconds)
	{
		return M_DrawAtShot * (1.f - M_SecondsSinceShot / SnapSeconds);
	}
	const float Seconds = M_SecondsSinceShot - SnapSeconds;
	const float Fade = FMath::Exp(-Seconds / SwingFade) * (1.f - M_SecondsSinceShot / SettledSeconds);
	return -M_DrawAtShot * SwingPast * Fade * FMath::Sin(UE_TWO_PI * Seconds / SwingSeconds);
}

float FPDHornBowMotion::GetKick() const
{
	using namespace PDHornBowMotionPrivate;
	if (M_SecondsSinceShot < DipSeconds)
	{
		return -M_DrawAtShot * DipDegrees * FMath::Sin(UE_PI * M_SecondsSinceShot / DipSeconds);
	}
	const float Share = (M_SecondsSinceShot - DipSeconds) / RearSeconds;
	return Share < 1.f ? M_DrawAtShot * RearDegrees * FMath::Sin(UE_PI * Share) : 0.f;
}

float FPDHornBowMotion::GetShake() const
{
	using namespace PDHornBowMotionPrivate;
	const float Seconds = M_SecondsSinceShot - SnapSeconds;
	if (Seconds <= 0.f || M_SecondsSinceShot >= SettledSeconds)
	{
		return 0.f;
	}
	return M_DrawAtShot * FMath::Exp(-Seconds / ShakeFade) * FMath::Sin(UE_TWO_PI * ShakesPerSecond * Seconds)
		* (1.f - M_SecondsSinceShot / SettledSeconds);
}

FPDHornBowPose FPDHornBowMotion::GetPose() const
{
	using namespace PDHornBowMotionPrivate;
	FPDHornBowPose Pose;
	const float Awake = 1.f - FMath::Min(M_Droop, 1.f);
	const float Breath = BreathDraw * Awake * static_cast<float>(FMath::Sin(UE_DOUBLE_TWO_PI * M_Seconds / BreathSeconds));
	Pose.Draw = GetEased(M_DrawShare) + GetDrawAfterShot() + Breath * (1.f - M_DrawShare);
	Pose.Kick = GetKick();
	Pose.Shake = GetShake();
	Pose.Spine = GetEased(M_Growth);
	Pose.Droop = M_Droop;
	Pose.Charge = M_Charge;
	const float Pulse = 0.75f + 0.25f * static_cast<float>(FMath::Sin(UE_DOUBLE_TWO_PI * M_Seconds / BudPulseSeconds));
	Pose.Bud = M_Bud * Pulse;
	// It pushes a little too far out and sinks back.
	const float Left = 1.f - M_Emerged;
	Pose.Size = M_Emerged >= 1.f ? 1.f : 1.f - FMath::Square(Left) * (1.f - 2.2f * M_Emerged);
	return Pose;
}
