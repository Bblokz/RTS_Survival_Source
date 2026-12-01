// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"

#include "FarLaunchAudioDataAsset.generated.h"

class USoundAttenuation;
class USoundBase;
class USoundConcurrency;

/** How far a weapon is heard; picks the near/far attenuation and the far voice cap. */
UENUM(BlueprintType)
enum class EFarLaunchSizeClass : uint8
{
	SmallArms,
	SmallCaliber,
	Medium,
	Heavy,
	SuperHeavy
};

/** How a launch sound's level is set when it fires (see URTSAudioDeveloperSettings > Calibre Loudness). */
UENUM(BlueprintType)
enum class ELaunchLoudnessGroup : uint8
{
	// Plays at its own level, as before (small arms, rifle grenades, MGs under 20 mm).
	None,
	// Evened out to the reference level, then raised by the calibre curve.
	Cannon,
	// A cannon that fires bursts: like Cannon, plus the autocannon offset.
	Autocannon,
	// Lasers, rail guns, rockets, Panzerfaust and the like: evened out to the reference level, no calibre curve.
	NonCannon
};

/** Distance behaviour shared by every weapon of one size class. */
USTRUCT(BlueprintType)
struct FFarLaunchSizeClassAudio
{
	GENERATED_BODY()

	/** Replaces the weapon's own launch (or impact) attenuation when the sound has a far layer: the close-up sound
	 * fades out over the distance where the far layer fades in. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Far Launch Audio")
	TObjectPtr<USoundAttenuation> NearAttenuation = nullptr;

	/** Fades the far layer in from silence near the gun, then carries it to the class range with an air-absorption
	 * low pass. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Far Launch Audio")
	TObjectPtr<USoundAttenuation> FarAttenuation = nullptr;

	/** Separate voice cap for far layers, so distant guns never steal voices from the close-up shots. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Far Launch Audio")
	TObjectPtr<USoundConcurrency> FarConcurrency = nullptr;
};

/** The far layer of one launch or impact sound. */
USTRUCT(BlueprintType)
struct FFarLaunchSound
{
	GENERATED_BODY()

	/** Distant version of the sound (a cue that picks one of its far variations at random); its volume is set
	 * on the cue itself. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Far Launch Audio")
	TObjectPtr<USoundBase> FarSound = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Far Launch Audio")
	EFarLaunchSizeClass SizeClass = EFarLaunchSizeClass::Medium;

	/** Launch sounds only: how this sound's level is set when it fires. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Calibre Loudness")
	ELaunchLoudnessGroup LoudnessGroup = ELaunchLoudnessGroup::None;

	/** Measured loudness of one shot of this cue as it plays today (wave, cue nodes and cue volume; K-weighted 50 ms
	 * peak, dB). Written by Source/Tools/LongRangeAudio/lr_loudness_data.py; rerun it after replacing the sound. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Calibre Loudness",
		meta = (EditCondition = "LoudnessGroup != ELaunchLoudnessGroup::None"))
	float MeasuredShotLevelDb = 0.f;

	/** Calibre used for the curve when the firing weapon reports none (mm). The weapon's own calibre wins otherwise, so a
	 * cue shared by guns of different calibres gets each gun's level. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Calibre Loudness",
		meta = (EditCondition = "LoudnessGroup != ELaunchLoudnessGroup::None"))
	float DefaultCalibreMm = 0.f;

	/** Hand tweak on top of the measured level (dB, + is louder). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Calibre Loudness",
		meta = (EditCondition = "LoudnessGroup != ELaunchLoudnessGroup::None"))
	float LevelOffsetDb = 0.f;
};

/**
 * @brief Far layers of weapon launch sounds, so fights stay audible when the camera is zoomed out or looks away.
 * UFarLaunchAudioSubsystem looks a launch sound up in FarLayersByLaunchSound every time a weapon fires it: when found,
 * the close-up shot plays with its size class's NearAttenuation and the far layer plays with FarAttenuation on top.
 * Launch sounds without an entry play exactly as before. Impact sounds work the same way through FarLayersByImpactSound
 * and ImpactSizeClasses. Built by Source/Tools/LongRangeAudio; assigned in Project Settings > Game > RTS Audio Settings >
 * Far Launch Audio Data.
 */
UCLASS(BlueprintType)
class RTS_SURVIVAL_API UFarLaunchAudioDataAsset : public UDataAsset
{
	GENERATED_BODY()

public:
	/** Launch sound cue (as set on the weapon's Weapon VFX) -> its far layer. */
	UPROPERTY(EditAnywhere, Category = "Far Layers")
	TMap<TObjectPtr<USoundBase>, FFarLaunchSound> FarLayersByLaunchSound;

	UPROPERTY(EditAnywhere, Category = "Size Classes")
	TMap<EFarLaunchSizeClass, FFarLaunchSizeClassAudio> SizeClasses;

	/** Impact sound cue (Weapon VFX surface impacts, bounce, HE/HEAT overwrites; bomb, ICBM and laser impacts) -> its
	 * far layer. Small arms impacts have none and play as before. */
	UPROPERTY(EditAnywhere, Category = "Far Layers")
	TMap<TObjectPtr<USoundBase>, FFarLaunchSound> FarLayersByImpactSound;

	/** Distance behaviour of impacts per size class: NearAttenuation replaces the weapon's ImpactAttenuation for impact
	 * sounds that have a far layer. */
	UPROPERTY(EditAnywhere, Category = "Size Classes")
	TMap<EFarLaunchSizeClass, FFarLaunchSizeClassAudio> ImpactSizeClasses;

	/** Weapons with one of these impact attenuations (small arms) never get an impact far layer, even when they share an
	 * impact sound with a cannon (rifles hitting stone use the small calibre stone impact). */
	UPROPERTY(EditAnywhere, Category = "Far Layers")
	TSet<TObjectPtr<USoundAttenuation>> ImpactAttenuationsWithoutFarLayer;

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(class FDataValidationContext& Context) const override;
#endif
};
