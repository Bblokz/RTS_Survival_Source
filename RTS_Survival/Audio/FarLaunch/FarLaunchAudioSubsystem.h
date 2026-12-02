// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "FarLaunchAudioSubsystem.generated.h"

class UFarLaunchAudioDataAsset;
class USoundAttenuation;
class USoundBase;
class USoundConcurrency;
struct FFarLaunchSizeClassAudio;
struct FFarLaunchSound;

/**
 * @brief Plays weapon launch sounds with a far layer, so guns stay audible when the camera is zoomed out or looks away.
 * Every weapon launch goes through PlayLaunchSoundAtLocation. Launch sounds listed in UFarLaunchAudioDataAsset play
 * the close-up shot with their size class's near attenuation (fades out with distance) plus the far layer (fades in
 * and carries to 260-800 m); all other sounds play exactly as before. Weapon impacts (shell hits, explosions, bounces)
 * go through PlayImpactSoundAtLocation / PlayImpactFarLayerAtLocation the same way. RTS.Audio.FarLaunchLayers 0 and
 * RTS.Audio.FarImpactLayers 0 turn far layers off for A/B listening. A far layer is skipped while the listener is inside the
 * distance where its far attenuation is still silent (RTS.Audio.SkipSilentFarLayers), so close fights hold no far voices.
 * Data: Project Settings > Game > RTS Audio Settings > Far Launch Audio Data.
 */
UCLASS()
class RTS_SURVIVAL_API UFarLaunchAudioSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;

	/**
	 * @brief Plays a weapon launch sound and, when it has one, its far layer on top.
	 * @param LaunchSound The weapon's launch sound (Weapon VFX LaunchSound).
	 * @param Location Where the shot is fired.
	 * @param WeaponAttenuation The weapon's own launch attenuation; used when the sound has no far layer.
	 * @param WeaponConcurrency The weapon's own launch concurrency; kept for the close-up shot either way.
	 * @param WeaponCalibreMm Calibre of the firing weapon for Calibre Loudness; 0 uses the sound's default calibre.
	 */
	UFUNCTION(BlueprintCallable, Category = "Audio|Far Launch")
	void PlayLaunchSound(USoundBase* LaunchSound, const FVector& Location, USoundAttenuation* WeaponAttenuation,
	                     USoundConcurrency* WeaponConcurrency, const float WeaponCalibreMm = 0.f);

	/**
	 * @brief Calibre Loudness volume for a launch sound, for weapons that play their launch audio themselves.
	 * @param LaunchSound The weapon's launch sound.
	 * @param WeaponCalibreMm Calibre of the firing weapon; 0 uses the sound's default calibre.
	 * @return Volume multiplier (1 when the sound keeps its own level or RTS.Audio.CalibreLoudness is 0).
	 */
	UFUNCTION(BlueprintPure, Category = "Audio|Far Launch")
	float GetLaunchVolumeMultiplier(USoundBase* LaunchSound, const float WeaponCalibreMm = 0.f) const;

	/** @return Whether this launch sound gets a far layer (data loaded and RTS.Audio.FarLaunchLayers on). */
	UFUNCTION(BlueprintPure, Category = "Audio|Far Launch")
	bool HasFarLayer(USoundBase* LaunchSound) const;

	/**
	 * @brief Entry point for weapon code: PlayLaunchSound in game worlds, a plain PlaySoundAtLocation elsewhere.
	 * @param WorldContextObject Anything in the world the weapon lives in.
	 * @param LaunchSound The weapon's launch sound.
	 * @param Location Where the shot is fired.
	 * @param WeaponAttenuation The weapon's own launch attenuation.
	 * @param WeaponConcurrency The weapon's own launch concurrency.
	 * @param WeaponCalibreMm Calibre of the firing weapon for Calibre Loudness; 0 uses the sound's default calibre.
	 */
	UFUNCTION(BlueprintCallable, Category = "Audio|Far Launch", meta = (WorldContext = "WorldContextObject"))
	static void PlayLaunchSoundAtLocation(const UObject* WorldContextObject, USoundBase* LaunchSound,
	                                      const FVector& Location, USoundAttenuation* WeaponAttenuation,
	                                      USoundConcurrency* WeaponConcurrency, const float WeaponCalibreMm = 0.f);

	/**
	 * @brief Bounce Loudness volume: armour bounces of bigger guns play louder (RTS Audio Settings > Bounce Loudness).
	 * @param WeaponCalibreMm Calibre of the weapon whose shell bounced.
	 * @return Volume multiplier for the bounce and its far layer; 1 at or below the reference calibre, or when
	 * RTS.Audio.CalibreLoudness is 0.
	 */
	UFUNCTION(BlueprintPure, Category = "Audio|Far Launch")
	static float GetBounceVolumeMultiplier(const float WeaponCalibreMm);

	/**
	 * @brief Plays a weapon impact sound and, when it has one, its far layer on top (shells, explosions, bounces).
	 * @param ImpactSound The impact sound (surface impact, bounce or HE/HEAT overwrite).
	 * @param Location Where the shell hits.
	 * @param WeaponAttenuation The weapon's own impact attenuation; used when the sound has no far layer.
	 * @param WeaponConcurrency The weapon's own impact concurrency; kept for the close-up sound either way.
	 * @param VolumeMultiplier Applied to the close-up sound and its far layer alike (bounces: GetBounceVolumeMultiplier).
	 */
	UFUNCTION(BlueprintCallable, Category = "Audio|Far Launch")
	void PlayImpactSound(USoundBase* ImpactSound, const FVector& Location, USoundAttenuation* WeaponAttenuation,
	                     USoundConcurrency* WeaponConcurrency, const float VolumeMultiplier = 1.f);

	/**
	 * @brief For impact sounds the caller plays itself (pooled audio components): plays only the far layer.
	 * @param ImpactSound The impact sound the caller is about to play.
	 * @param Location Where the shell hits.
	 * @param WeaponAttenuation The weapon's own impact attenuation.
	 * @param VolumeMultiplier Volume of the far layer; pass the same one the caller plays the close-up sound with.
	 * @return The attenuation the caller must play the close-up sound with: the size class's near attenuation when a
	 * far layer played, else WeaponAttenuation.
	 */
	UFUNCTION(BlueprintCallable, Category = "Audio|Far Launch")
	USoundAttenuation* PlayImpactFarLayer(USoundBase* ImpactSound, const FVector& Location,
	                                      USoundAttenuation* WeaponAttenuation, const float VolumeMultiplier = 1.f);

	/** @return Whether this impact sound gets a far layer (data loaded and RTS.Audio.FarImpactLayers on). */
	UFUNCTION(BlueprintPure, Category = "Audio|Far Launch")
	bool HasImpactFarLayer(USoundBase* ImpactSound) const;

	/**
	 * @brief Entry point for weapon code: PlayImpactSound in game worlds, a plain PlaySoundAtLocation elsewhere.
	 * @param WorldContextObject Anything in the world the weapon lives in.
	 * @param ImpactSound The impact sound.
	 * @param Location Where the shell hits.
	 * @param WeaponAttenuation The weapon's own impact attenuation.
	 * @param WeaponConcurrency The weapon's own impact concurrency.
	 * @param VolumeMultiplier Applied to the close-up sound and its far layer alike (bounces: GetBounceVolumeMultiplier).
	 */
	UFUNCTION(BlueprintCallable, Category = "Audio|Far Launch", meta = (WorldContext = "WorldContextObject"))
	static void PlayImpactSoundAtLocation(const UObject* WorldContextObject, USoundBase* ImpactSound,
	                                      const FVector& Location, USoundAttenuation* WeaponAttenuation,
	                                      USoundConcurrency* WeaponConcurrency, const float VolumeMultiplier = 1.f);

	/**
	 * @brief Static form of PlayImpactFarLayer for pooled impact voices.
	 * @param WorldContextObject Anything in the world the weapon lives in.
	 * @param ImpactSound The impact sound the caller is about to play.
	 * @param Location Where the shell hits.
	 * @param WeaponAttenuation The weapon's own impact attenuation.
	 * @param VolumeMultiplier Volume of the far layer; pass the same one the caller plays the close-up sound with.
	 * @return The attenuation for the close-up sound (near attenuation when a far layer played, else WeaponAttenuation).
	 */
	static USoundAttenuation* PlayImpactFarLayerAtLocation(const UObject* WorldContextObject, USoundBase* ImpactSound,
	                                                       const FVector& Location,
	                                                       USoundAttenuation* WeaponAttenuation,
	                                                       const float VolumeMultiplier = 1.f);

private:
	UPROPERTY()
	TObjectPtr<UFarLaunchAudioDataAsset> M_Data;

	void LoadData();

	/**
	 * @brief Finds the far layer of a launch sound and the distance settings of its size class.
	 * @param LaunchSound The weapon's launch sound.
	 * @param OutClassAudio Set to the size class settings when a usable far layer is found.
	 * @return The far layer, or nullptr when the sound plays without one.
	 */
	const FFarLaunchSound* FindFarLayer(USoundBase* LaunchSound, const FFarLaunchSizeClassAudio*& OutClassAudio) const;

	/** @return The launch sound's data entry whether or not far layers are on (Calibre Loudness reads it); nullptr if
	 * the sound is not listed. */
	const FFarLaunchSound* FindLaunchEntry(USoundBase* LaunchSound) const;

	/** @return Whether the weapon's impact attenuation marks it as small arms (no impact far layer). */
	bool GetIsImpactAttenuationWithoutFarLayer(const USoundAttenuation* WeaponAttenuation) const;

	/** Impact counterpart of FindFarLayer (FarLayersByImpactSound, ImpactSizeClasses, RTS.Audio.FarImpactLayers). */
	const FFarLaunchSound* FindImpactFarLayer(USoundBase* ImpactSound,
	                                          const FFarLaunchSizeClassAudio*& OutClassAudio) const;
};
