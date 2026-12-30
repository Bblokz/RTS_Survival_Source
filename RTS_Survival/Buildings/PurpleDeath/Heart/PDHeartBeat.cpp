// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDHeartBeat.h"

namespace PDHeartBeatPrivate
{
	constexpr float SecondsPerMinute = 60.f;
	// Size and length of a beat glide to their new value within the pause between two beats.
	constexpr float GlideSeconds = 0.08f;
	// A long frame, as after loading, must not swallow a whole beat with its sounds.
	constexpr float LongestStepSeconds = 0.25f;
	constexpr int32 MostHardBeatsWaiting = 3;

	/** @return Whether a phase was passed on the way From -> To; To may lie beyond 1. */
	bool GetIsPassed(const double From, const double To, const double Cue)
	{
		const double Next = Cue > From ? Cue : Cue + 1.0;
		return Next <= To;
	}

	/** @return The same number for the same beat on every PC. */
	float GetNoise(const int32 Beat, const uint32 Salt)
	{
		return FRandomStream(HashCombineFast(GetTypeHash(Beat), Salt)).FRand();
	}

	float Glide(const float From, const float To, const float Seconds)
	{
		return FMath::Lerp(To, From, FMath::Exp(-Seconds / GlideSeconds));
	}
}

void FPDHeartBeat::SetFixedRate(const float BeatsPerMinute)
{
	constexpr float MostBeatsPerMinute = 240.f;
	M_FixedRate = FMath::Clamp(BeatsPerMinute, 0.f, MostBeatsPerMinute);
}

void FPDHeartBeat::PlayHardBeat()
{
	if (not bM_IsDying)
	{
		M_HardBeatsWaiting = FMath::Min(M_HardBeatsWaiting + 1, PDHeartBeatPrivate::MostHardBeatsWaiting);
	}
}

void FPDHeartBeat::StartDeath()
{
	bM_IsDying = true;
	M_HardBeatsWaiting = 0;
}

float FPDHeartBeat::GetWantedRate(const FPDHeartBeatSettings& Settings, const bool bIsUnderAttack) const
{
	if (M_FixedRate > 0.f)
	{
		return M_FixedRate;
	}
	return bIsUnderAttack && Settings.bFasterUnderAttack ? Settings.AttackedRate : Settings.RestRate;
}

void FPDHeartBeat::StartNewBeat(const FPDHeartBeatSettings& Settings, const bool bIsUneven)
{
	++M_NumBeats;
	bM_IsHardBeat = M_HardBeatsWaiting > 0;
	M_WantedStrength = 1.f;
	M_WantedLengthFactor = 1.f;
	if (bM_IsHardBeat)
	{
		--M_HardBeatsWaiting;
		M_WantedStrength = Settings.HardBeatStrength;
		return;
	}
	if (bIsUneven)
	{
		constexpr uint32 LengthSalt = 17;
		constexpr uint32 StrengthSalt = 91;
		const float Offset = 2.f * PDHeartBeatPrivate::GetNoise(M_NumBeats, LengthSalt) - 1.f;
		M_WantedLengthFactor = 1.f + Settings.UnevenLength * Offset;
		M_WantedStrength = 1.f - Settings.UnevenStrength * PDHeartBeatPrivate::GetNoise(M_NumBeats, StrengthSalt);
	}
}

EPDHeartCue FPDHeartBeat::Advance(const float Seconds, const FPDHeartBeatSettings& Settings, const float HealthShare,
                                  const bool bIsUnderAttack)
{
	using namespace PDHeartBeatPrivate;
	const float Step = FMath::Clamp(Seconds, 0.f, LongestStepSeconds);
	if (bM_IsDying)
	{
		return AdvanceDeath(Step, Settings);
	}
	const float WantedRate = GetWantedRate(Settings, bIsUnderAttack);
	M_Rate = M_Rate < 0.f ? WantedRate : FMath::FInterpConstantTo(M_Rate, WantedRate, Step, Settings.RateChangePerSecond);
	M_Pose.Strength = Glide(M_Pose.Strength, M_WantedStrength, Step);
	M_LengthFactor = Glide(M_LengthFactor, M_WantedLengthFactor, Step);

	double Move = Step * M_Rate / (SecondsPerMinute * FMath::Max(M_LengthFactor, UE_KINDA_SMALL_NUMBER));
	const bool bHurries = M_HardBeatsWaiting > 0 && not bM_IsHardBeat;
	if (bHurries)
	{
		// Up to the pause and no further: the hard beat itself has the normal speed.
		const double ToPause = FMath::Frac(NewBeatPhase - M_Phase);
		Move = FMath::Max(Move, FMath::Min(Move * Settings.HurryToHardBeat, ToPause + UE_DOUBLE_KINDA_SMALL_NUMBER));
	}
	const double Next = M_Phase + Move;
	EPDHeartCue Cues = EPDHeartCue::None;
	Cues |= GetIsPassed(M_Phase, Next, ForePhase) ? EPDHeartCue::Fore : EPDHeartCue::None;
	Cues |= GetIsPassed(M_Phase, Next, MainPhase) ? EPDHeartCue::Main : EPDHeartCue::None;
	Cues |= GetIsPassed(M_Phase, Next, OpenPhase) ? EPDHeartCue::Open : EPDHeartCue::None;
	if (GetIsPassed(M_Phase, Next, NewBeatPhase))
	{
		StartNewBeat(Settings, Settings.bUnevenAtLowHealth && HealthShare < Settings.UnevenBelowHealth);
	}
	M_Phase = FMath::Frac(Next);
	M_Pose.Phase = static_cast<float>(M_Phase);
	return Cues;
}

EPDHeartCue FPDHeartBeat::AdvanceDeath(const float Seconds, const FPDHeartBeatSettings& Settings)
{
	const float Before = M_DeathSeconds;
	M_DeathSeconds += Seconds;
	const float SinkStart = Settings.bLastSqueeze ? Settings.SqueezeSeconds + Settings.HoldSeconds : 0.f;
	const float Squeeze = Settings.bLastSqueeze ? FMath::SmoothStep(0.f, Settings.SqueezeSeconds, M_DeathSeconds) : 0.f;
	// The beat stands still where it was and fades, while the squeeze takes its place.
	M_Pose.Strength = PDHeartBeatPrivate::Glide(M_Pose.Strength, 0.f, Seconds);
	constexpr float TremorShare = 0.05f;
	constexpr float TremorPerSecond = 9.f;
	M_Pose.Clench = Squeeze * (1.f + TremorShare * FMath::Sin(UE_TWO_PI * TremorPerSecond * M_DeathSeconds));
	M_Pose.Sag = FMath::SmoothStep(SinkStart, SinkStart + Settings.SinkSeconds, M_DeathSeconds);
	EPDHeartCue Cues = EPDHeartCue::None;
	Cues |= Settings.bLastSqueeze && Before <= 0.f && M_DeathSeconds > 0.f ? EPDHeartCue::Main : EPDHeartCue::None;
	Cues |= Before <= SinkStart && M_DeathSeconds > SinkStart ? EPDHeartCue::Sink : EPDHeartCue::None;
	return Cues;
}

bool FPDHeartBeat::GetHasSunk(const FPDHeartBeatSettings& Settings) const
{
	const float SinkStart = Settings.bLastSqueeze ? Settings.SqueezeSeconds + Settings.HoldSeconds : 0.f;
	return bM_IsDying && M_DeathSeconds >= SinkStart + Settings.SinkSeconds;
}
