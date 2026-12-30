// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDNestMotion.h"

namespace PDNestMotionPrivate
{
	constexpr float CutSeconds = PDNestClips::CutRows / PDNestClips::CutRowsPerSecond;

	// The three formulas below are those of the sketch (motion.py); nest.hlsl has the first two as well.
	float GetBeatCurve(const float Beat)
	{
		const float Place = FMath::Frac(Beat);
		return FMath::SmoothStep(0.f, 0.22f, Place) * (1.f - FMath::SmoothStep(0.26f, 0.85f, Place));
	}

	float GetEased(const float From, const float To, const float Start, const float End, const float Time)
	{
		return FMath::Lerp(From, To, FMath::SmoothStep(Start, End, Time));
	}

	/** It rises a little, sinks too far and settles. */
	float GetCutCurve(const float Seconds)
	{
		if (Seconds < 0.5f)
		{
			return GetEased(0.f, -0.05f, 0.f, 0.5f, Seconds);
		}
		return Seconds < 2.9f ? GetEased(-0.05f, 1.06f, 0.5f, 2.9f, Seconds) : GetEased(1.06f, 1.f, 2.9f, 4.f, Seconds);
	}
}

void FPDNestCup::Advance(const float Seconds, const EPDEggState EggState, const float Growth)
{
	// A cup that has to change on its own does it within a second or so.
	constexpr float RowsPerSecond = 30.f;
	constexpr float OpenSeconds = UPDEggComponent::OpenSeconds;
	M_HatchSeconds = EggState == EPDEggState::Hatching ? M_HatchSeconds + Seconds : 0.f;
	switch (EggState)
	{
	case EPDEggState::Growing:
		MoveRowTo(FMath::Lerp<float>(PDNestClips::RegrowStartRow, PDNestClips::RegrowEndRow, Growth), RowsPerSecond * Seconds);
		if (M_Light > 1.f)
		{
			FadeLight(Seconds);
			break;
		}
		M_Light = FMath::Min(Growth, M_Light + Seconds);
		break;
	case EPDEggState::Ripe:
		MoveRowTo(PDNestClips::RegrowEndRow, RowsPerSecond * Seconds);
		M_Light = FMath::Min(1.f, (M_Light > 1.f ? 0.f : M_Light) + Seconds);
		break;
	case EPDEggState::Hatching:
		M_Row = FMath::Min<float>(PDNestClips::HatchStartRow + M_HatchSeconds * PDNestClips::HatchRowsPerSecond, PDNestClips::HatchEndRow);
		if (M_HatchSeconds > OpenSeconds)
		{
			FadeLight(Seconds);
		}
		break;
	default:
		MoveRowTo(PDNestClips::RegrowStartRow, RowsPerSecond * Seconds);
		FadeLight(Seconds);
	}
}

void FPDNestCup::FadeLight(const float Seconds)
{
	constexpr float FadeSeconds = 1.1f;
	const float Step = Seconds / FadeSeconds;
	if (M_Light < 1.f)
	{
		M_Light = FMath::Max(M_Light - Step, 0.f);
		return;
	}
	// The end of the purple light looks the same as the start of the red.
	M_Light = M_Light + Step >= 2.f ? 0.f : M_Light + Step;
}

void FPDNestCup::MoveRowTo(const float WantedRow, const float MostRows)
{
	// The last shape of the hatch is the first one of the growth.
	const bool bIsAfterHatch = M_Row >= PDNestClips::HatchStartRow;
	M_Row = FMath::FInterpConstantTo(bIsAfterHatch ? PDNestClips::RegrowStartRow : M_Row, WantedRow, MostRows, 1.f);
}

void FPDNestMotion::StartAt(const float Share)
{
	constexpr float OtherPace = 7.f;
	M_IdleRow = FMath::Frac(Share) * PDNestClips::IdleRows;
	M_Beat = FMath::Frac(Share * OtherPace);
}

void FPDNestMotion::Advance(const float Seconds, const FPDNestMotionSettings& Settings)
{
	M_IdleRow = FMath::Fmod(M_IdleRow + Seconds * PDNestClips::IdleRowsPerSecond, static_cast<float>(PDNestClips::IdleRows));
	M_Beat = FMath::Frac(M_Beat + Seconds / Settings.BeatSeconds);

	const float CutSpeed = bM_IsDying ? Settings.DeathSpeed : bM_IsConnected ? -Settings.ReconnectSpeed : 1.f;
	M_CutSeconds = FMath::Clamp(M_CutSeconds + Seconds * CutSpeed, 0.f, PDNestMotionPrivate::CutSeconds);
	if (bM_IsDying && M_CutSeconds >= PDNestMotionPrivate::CutSeconds)
	{
		M_Wither = FMath::Min(M_Wither + Seconds / Settings.WitherSeconds, 1.f);
	}
}

float FPDNestMotion::GetLiveliness() const
{
	constexpr float DyingLightSeconds = 1.6f;
	return 1.f - FMath::SmoothStep(0.f, DyingLightSeconds, M_CutSeconds);
}

FVector4 FPDNestMotion::GetPose() const
{
	return FVector4(M_IdleRow, M_Beat, M_CutSeconds * PDNestClips::CutRowsPerSecond + M_Wither, 0.0);
}

FVector FPDNestMotion::GetEggOffset(const FPDNestEggSway& Sway) const
{
	const float Breath = FMath::Sin(UE_TWO_PI * M_IdleRow / PDNestClips::IdleRows);
	const FVector Alive = Sway.Idle * Breath + Sway.Swell * PDNestMotionPrivate::GetBeatCurve(M_Beat - Sway.Delay);
	return Alive * GetLiveliness() + Sway.Cut * PDNestMotionPrivate::GetCutCurve(M_CutSeconds);
}
