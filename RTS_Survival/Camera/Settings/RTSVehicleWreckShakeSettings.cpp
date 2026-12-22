// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTSVehicleWreckShakeSettings.h"

URTSVehicleWreckShakeSettings::URTSVehicleWreckShakeSettings()
{
	// Light: a quick, high snap that is over almost at once.
	LightProfile.DurationSeconds = 0.55f;
	LightProfile.BlendOutSeconds = 0.15f;
	LightProfile.KickPitchDegrees = 0.8f;
	LightProfile.KickRollDegrees = 0.35f;
	LightProfile.KickFrequencyHz = 7.f;
	LightProfile.KickDecayPerSecond = 9.f;
	LightProfile.HeavePitchDegrees = 0.25f;
	LightProfile.HeaveFrequencyHz = 2.2f;
	LightProfile.HeaveDecayPerSecond = 4.f;
	LightProfile.FovPunchDegrees = 0.5f;
	LightProfile.FovPunchDecayPerSecond = 10.f;
	LightProfile.RumbleDegrees = 0.f;

	// Medium: a firmer kick with a noticeable sag and rebound.
	MediumProfile.DurationSeconds = 0.85f;
	MediumProfile.BlendOutSeconds = 0.25f;
	MediumProfile.KickPitchDegrees = 1.4f;
	MediumProfile.KickRollDegrees = 0.6f;
	MediumProfile.KickFrequencyHz = 5.f;
	MediumProfile.KickDecayPerSecond = 6.f;
	MediumProfile.HeavePitchDegrees = 0.55f;
	MediumProfile.HeaveFrequencyHz = 1.6f;
	MediumProfile.HeaveDecayPerSecond = 2.8f;
	MediumProfile.FovPunchDegrees = 1.f;
	MediumProfile.FovPunchDecayPerSecond = 7.f;
	MediumProfile.RumbleDegrees = 0.08f;
	MediumProfile.RumbleFrequencyHz = 14.f;
	MediumProfile.RumblePeakSeconds = 0.25f;

	// Heavy: a deep, slow thump, a long heave and the ground still rumbling afterwards.
	HeavyProfile.DurationSeconds = 1.3f;
	HeavyProfile.BlendOutSeconds = 0.4f;
	HeavyProfile.KickPitchDegrees = 2.2f;
	HeavyProfile.KickRollDegrees = 0.9f;
	HeavyProfile.KickFrequencyHz = 3.4f;
	HeavyProfile.KickDecayPerSecond = 4.f;
	HeavyProfile.HeavePitchDegrees = 0.9f;
	HeavyProfile.HeaveFrequencyHz = 1.1f;
	HeavyProfile.HeaveDecayPerSecond = 1.8f;
	HeavyProfile.FovPunchDegrees = 1.6f;
	HeavyProfile.FovPunchDecayPerSecond = 5.f;
	HeavyProfile.RumbleDegrees = 0.2f;
	HeavyProfile.RumbleFrequencyHz = 12.f;
	HeavyProfile.RumblePeakSeconds = 0.35f;
}

const FVehicleWreckShakeProfile& URTSVehicleWreckShakeSettings::GetProfile(const EVehicleWreckShakeWeight Weight) const
{
	switch (Weight)
	{
	case EVehicleWreckShakeWeight::Light:
		return LightProfile;
	case EVehicleWreckShakeWeight::Heavy:
		return HeavyProfile;
	case EVehicleWreckShakeWeight::Medium:
	default:
		return MediumProfile;
	}
}

float URTSVehicleWreckShakeSettings::GetWeightScale(const EVehicleWreckShakeWeight Weight) const
{
	switch (Weight)
	{
	case EVehicleWreckShakeWeight::Light:
		return LightScale;
	case EVehicleWreckShakeWeight::Heavy:
		return HeavyScale;
	case EVehicleWreckShakeWeight::Medium:
	default:
		return MediumScale;
	}
}
