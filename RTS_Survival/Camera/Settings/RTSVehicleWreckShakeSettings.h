// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "RTSVehicleWreckShakeSettings.generated.h"

/** Weight class of a destroyed vehicle; picks the wreck shake profile. Heavier classes shake harder, longer and slower. */
UENUM(BlueprintType)
enum class EVehicleWreckShakeWeight : uint8
{
	Light,
	Medium,
	Heavy
};

/**
 * @brief How one weight class of wreck shake moves the camera at shake scale 1.
 * The shake is rotation only (no translation), so it reads the same at every zoom level:
 * a sharp kick that rings down, a slow heave under it, an FOV punch like a pressure wave and, for heavy wrecks,
 * a late ground rumble.
 */
USTRUCT(BlueprintType)
struct FVehicleWreckShakeProfile
{
	GENERATED_BODY()

	/** Total length of the shake in seconds. */
	UPROPERTY(Config, EditAnywhere, Category="Timing", meta=(ClampMin="0.05"))
	float DurationSeconds = 0.8f;

	/** Fade-out at the end of the shake, in seconds. */
	UPROPERTY(Config, EditAnywhere, Category="Timing", meta=(ClampMin="0.0"))
	float BlendOutSeconds = 0.25f;

	/** Peak pitch of the opening kick in degrees. */
	UPROPERTY(Config, EditAnywhere, Category="Kick", meta=(ClampMin="0.0"))
	float KickPitchDegrees = 1.5f;

	/** Peak roll of the opening kick in degrees; the side is random per shake. */
	UPROPERTY(Config, EditAnywhere, Category="Kick", meta=(ClampMin="0.0"))
	float KickRollDegrees = 0.7f;

	/** How fast the kick rings, in Hz. Lower feels heavier. */
	UPROPERTY(Config, EditAnywhere, Category="Kick", meta=(ClampMin="0.1"))
	float KickFrequencyHz = 5.f;

	/** Exponential decay of the kick per second. */
	UPROPERTY(Config, EditAnywhere, Category="Kick", meta=(ClampMin="0.0"))
	float KickDecayPerSecond = 6.f;

	/** Peak pitch of the slow heave under the kick, in degrees. */
	UPROPERTY(Config, EditAnywhere, Category="Heave", meta=(ClampMin="0.0"))
	float HeavePitchDegrees = 0.6f;

	/** Heave frequency in Hz; one slow sag and rebound. */
	UPROPERTY(Config, EditAnywhere, Category="Heave", meta=(ClampMin="0.1"))
	float HeaveFrequencyHz = 1.6f;

	/** Exponential decay of the heave per second. */
	UPROPERTY(Config, EditAnywhere, Category="Heave", meta=(ClampMin="0.0"))
	float HeaveDecayPerSecond = 2.5f;

	/** FOV widening of the pressure punch in degrees. */
	UPROPERTY(Config, EditAnywhere, Category="Punch", meta=(ClampMin="0.0"))
	float FovPunchDegrees = 1.f;

	/** Exponential decay of the FOV punch per second. */
	UPROPERTY(Config, EditAnywhere, Category="Punch", meta=(ClampMin="0.0"))
	float FovPunchDecayPerSecond = 7.f;

	/** Peak pitch/yaw of the late ground rumble in degrees; 0 disables it. */
	UPROPERTY(Config, EditAnywhere, Category="Rumble", meta=(ClampMin="0.0"))
	float RumbleDegrees = 0.f;

	/** Rumble frequency in Hz. */
	UPROPERTY(Config, EditAnywhere, Category="Rumble", meta=(ClampMin="0.1"))
	float RumbleFrequencyHz = 13.f;

	/** Seconds after the blast at which the rumble peaks. */
	UPROPERTY(Config, EditAnywhere, Category="Rumble", meta=(ClampMin="0.01"))
	float RumblePeakSeconds = 0.3f;
};

/**
 * @brief Project Settings > Game > RTS Vehicle Wreck Shake.
 * A camera shake of its own for tanks, armoured cars and trains blowing up and aircraft crashing into the ground,
 * played only when the wreck is on screen, scaled by the vehicle's weight class.
 * Independent of the projectile shake toggles in RTS Camera Shake; respects the player's camera shake option.
 */
UCLASS(Config=Game, DefaultConfig, meta=(DisplayName="RTS Vehicle Wreck Shake"))
class URTSVehicleWreckShakeSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	URTSVehicleWreckShakeSettings();

	virtual FName GetCategoryName() const override { return TEXT("Game"); }

	const FVehicleWreckShakeProfile& GetProfile(EVehicleWreckShakeWeight Weight) const;
	float GetWeightScale(EVehicleWreckShakeWeight Weight) const;

	UPROPERTY(Config, EditAnywhere, Category="Global")
	bool bEnableWreckShake = true;

	/** The main menu battles film through their own camera behind the menu: no wreck shake there by default. */
	UPROPERTY(Config, EditAnywhere, Category="Global")
	bool bShakeInMainMenu = false;

	/** Shake scale multiplier per weight class on top of the profile; use for quick balancing. */
	UPROPERTY(Config, EditAnywhere, Category="Global", meta=(ClampMin="0.0"))
	float LightScale = 1.f;

	UPROPERTY(Config, EditAnywhere, Category="Global", meta=(ClampMin="0.0"))
	float MediumScale = 1.f;

	UPROPERTY(Config, EditAnywhere, Category="Global", meta=(ClampMin="0.0"))
	float HeavyScale = 1.f;

	/** Extra shake scale of an aircraft crash on top of its weight class: it falls out of the sky with its fuel aboard. */
	UPROPERTY(Config, EditAnywhere, Category="Global", meta=(ClampMin="0.0"))
	float AircraftCrashScale = 1.3f;

	/** Final shake scale cap after distance, merge bonus and the player's multiplier (which goes up to 5). */
	UPROPERTY(Config, EditAnywhere, Category="Global", meta=(ClampMin="0.0"))
	float MaxShakeScale = 1.6f;

	/** Extra angle around the view frustum that still counts as on screen, in degrees. */
	UPROPERTY(Config, EditAnywhere, Category="Visibility", meta=(ClampMin="0.0"))
	float FrustumMarginDegrees = 1.f;

	/** Full strength up to this distance from the camera, in cm. Max zoom puts the screen edges at about 7000 cm. */
	UPROPERTY(Config, EditAnywhere, Category="Distance", meta=(ClampMin="0.0"))
	float FullStrengthDistanceCm = 7000.f;

	/** No shake beyond this distance from the camera, in cm. */
	UPROPERTY(Config, EditAnywhere, Category="Distance", meta=(ClampMin="0.0"))
	float MaxDistanceCm = 14000.f;

	/** Strength left just inside MaxDistanceCm. */
	UPROPERTY(Config, EditAnywhere, Category="Distance", meta=(ClampMin="0.0", ClampMax="1.0"))
	float FarStrength = 0.4f;

	/** Wrecks that go up within this window merge into one shake: the heaviest one plays. */
	UPROPERTY(Config, EditAnywhere, Category="Merging", meta=(ClampMin="0.0"))
	float MergeWindowSeconds = 0.1f;

	/** Each extra wreck in a merged shake adds this much scale. */
	UPROPERTY(Config, EditAnywhere, Category="Merging", meta=(ClampMin="0.0"))
	float ExtraWreckScaleBonus = 0.1f;

	/** Cap on the extra-wreck bonus. */
	UPROPERTY(Config, EditAnywhere, Category="Merging", meta=(ClampMin="0.0"))
	float MaxExtraWreckScaleBonus = 0.25f;

	/** After a wreck shake starts, only a heavier class may interrupt it for this long, in seconds. */
	UPROPERTY(Config, EditAnywhere, Category="Merging", meta=(ClampMin="0.0"))
	float CooldownSeconds = 0.6f;

	UPROPERTY(Config, EditAnywhere, Category="Profiles")
	FVehicleWreckShakeProfile LightProfile;

	UPROPERTY(Config, EditAnywhere, Category="Profiles")
	FVehicleWreckShakeProfile MediumProfile;

	UPROPERTY(Config, EditAnywhere, Category="Profiles")
	FVehicleWreckShakeProfile HeavyProfile;
};
