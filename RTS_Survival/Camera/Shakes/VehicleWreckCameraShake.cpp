// Copyright (C) Bas Blokzijl - All rights reserved.

#include "VehicleWreckCameraShake.h"

namespace VehicleWreckShakePrivate
{
	// The FOV punch opens over this long instead of popping in one frame.
	constexpr float FovAttackSeconds = 0.03f;
	// The yaw share of the rumble, so the rumble is not a pure nod.
	constexpr float RumbleYawShare = 0.6f;
	// The roll rings a little faster than the pitch, so the kick twists instead of nodding straight.
	constexpr float RollFrequencyRatio = 1.3f;
	// A wreck spawning can hitch the frame it dies in; advancing the shake by at most this per frame delays the kick
	// instead of skipping past it (a 0.3 s hitch would otherwise jump over the heavy kick's peak at ~0.07 s).
	constexpr float MaxStepSeconds = 1.f / 30.f;
}

UVehicleWreckShakePattern::UVehicleWreckShakePattern(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
}

void UVehicleWreckShakePattern::EvaluateProfile(const FVehicleWreckShakeProfile& Profile, const float TimeSeconds,
                                                const float RollSign, FRotator& OutRotation, float& OutFov)
{
	using namespace VehicleWreckShakePrivate;
	const float T = FMath::Max(0.f, TimeSeconds);
	// Kick: starts at zero, peaks a quarter period in and rings down. Pitch dips the view toward the blast first.
	const float KickEnvelope = FMath::Exp(-Profile.KickDecayPerSecond * T);
	const float KickPitch = -Profile.KickPitchDegrees * KickEnvelope * FMath::Sin(UE_TWO_PI * Profile.KickFrequencyHz * T);
	const float KickRoll = Profile.KickRollDegrees * RollSign * KickEnvelope
		* FMath::Sin(UE_TWO_PI * Profile.KickFrequencyHz * RollFrequencyRatio * T);
	// Heave: one slow sag and rebound under the kick.
	const float Heave = Profile.HeavePitchDegrees * FMath::Exp(-Profile.HeaveDecayPerSecond * T)
		* FMath::Sin(UE_TWO_PI * Profile.HeaveFrequencyHz * T);
	// Rumble: t * exp(-t / peak) peaks at RumblePeakSeconds; normalised so the peak is RumbleDegrees.
	float RumblePitch = 0.f;
	float RumbleYaw = 0.f;
	if (Profile.RumbleDegrees > 0.f)
	{
		const float Peak = FMath::Max(Profile.RumblePeakSeconds, 0.01f);
		const float Envelope = (T / Peak) * FMath::Exp(1.f - T / Peak);
		RumblePitch = Profile.RumbleDegrees * Envelope * FMath::Sin(UE_TWO_PI * Profile.RumbleFrequencyHz * T);
		RumbleYaw = Profile.RumbleDegrees * RumbleYawShare * Envelope
			* FMath::Cos(UE_TWO_PI * Profile.RumbleFrequencyHz * 0.83f * T);
	}
	OutRotation = FRotator(KickPitch - Heave + RumblePitch, RumbleYaw, KickRoll);
	// Punch: the view widens for a moment like a pressure wave, then settles.
	const float Attack = 1.f - FMath::Exp(-T / FovAttackSeconds);
	OutFov = Profile.FovPunchDegrees * Attack * FMath::Exp(-Profile.FovPunchDecayPerSecond * T);
}

void UVehicleWreckShakePattern::GetShakePatternInfoImpl(FCameraShakeInfo& OutInfo) const
{
	const FVehicleWreckShakeProfile& Profile = GetDefault<URTSVehicleWreckShakeSettings>()->GetProfile(M_Weight);
	OutInfo.Duration = FCameraShakeDuration(Profile.DurationSeconds);
	// No blend in: the kick itself starts at zero.
	OutInfo.BlendIn = 0.f;
	OutInfo.BlendOut = FMath::Min(Profile.BlendOutSeconds, Profile.DurationSeconds);
}

void UVehicleWreckShakePattern::StartShakePatternImpl(const FCameraShakePatternStartParams& Params)
{
	M_Profile = GetDefault<URTSVehicleWreckShakeSettings>()->GetProfile(M_Weight);
	M_RollSign = FMath::RandBool() ? 1.f : -1.f;
	M_State.Start(this, Params);
}

void UVehicleWreckShakePattern::UpdateShakePatternImpl(const FCameraShakePatternUpdateParams& Params,
                                                       FCameraShakePatternUpdateResult& OutResult)
{
	const float BlendWeight = M_State.Update(FMath::Min(Params.DeltaTime, VehicleWreckShakePrivate::MaxStepSeconds));
	ApplyAtTime(M_State.GetElapsedTime(), BlendWeight, OutResult);
}

void UVehicleWreckShakePattern::ScrubShakePatternImpl(const FCameraShakePatternScrubParams& Params,
                                                      FCameraShakePatternUpdateResult& OutResult)
{
	const float BlendWeight = M_State.Scrub(Params.AbsoluteTime);
	ApplyAtTime(Params.AbsoluteTime, BlendWeight, OutResult);
}

void UVehicleWreckShakePattern::ApplyAtTime(const float TimeSeconds, const float BlendWeight,
                                            FCameraShakePatternUpdateResult& OutResult) const
{
	if (BlendWeight <= 0.f)
	{
		return;
	}
	FRotator Rotation;
	float Fov = 0.f;
	EvaluateProfile(M_Profile, TimeSeconds, M_RollSign, Rotation, Fov);
	OutResult.Rotation = Rotation;
	OutResult.FOV = Fov;
	OutResult.ApplyScale(BlendWeight);
}

bool UVehicleWreckShakePattern::IsFinishedImpl() const
{
	return not M_State.IsPlaying();
}

void UVehicleWreckShakePattern::StopShakePatternImpl(const FCameraShakePatternStopParams& Params)
{
	M_State.Stop(Params.bImmediately);
}

void UVehicleWreckShakePattern::TeardownShakePatternImpl()
{
	M_State = FCameraShakeState();
}

UVehicleWreckCameraShake::UVehicleWreckCameraShake(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	bSingleInstance = true;
	SetRootShakePattern(CreateDefaultSubobject<UVehicleWreckShakePattern>(TEXT("WreckShakePattern")));
}

void UVehicleWreckCameraShake::InitWeight(const EVehicleWreckShakeWeight Weight)
{
	M_Weight = Weight;
	if (UVehicleWreckShakePattern* const Pattern = Cast<UVehicleWreckShakePattern>(GetRootShakePattern()))
	{
		Pattern->SetWeight(Weight);
	}
}

TSubclassOf<UVehicleWreckCameraShake> UVehicleWreckCameraShake::GetShakeClassForWeight(
	const EVehicleWreckShakeWeight Weight)
{
	switch (Weight)
	{
	case EVehicleWreckShakeWeight::Light:
		return UVehicleWreckCameraShake_Light::StaticClass();
	case EVehicleWreckShakeWeight::Heavy:
		return UVehicleWreckCameraShake_Heavy::StaticClass();
	case EVehicleWreckShakeWeight::Medium:
	default:
		return UVehicleWreckCameraShake_Medium::StaticClass();
	}
}

UVehicleWreckCameraShake_Light::UVehicleWreckCameraShake_Light(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	InitWeight(EVehicleWreckShakeWeight::Light);
}

UVehicleWreckCameraShake_Medium::UVehicleWreckCameraShake_Medium(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	InitWeight(EVehicleWreckShakeWeight::Medium);
}

UVehicleWreckCameraShake_Heavy::UVehicleWreckCameraShake_Heavy(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	InitWeight(EVehicleWreckShakeWeight::Heavy);
}
