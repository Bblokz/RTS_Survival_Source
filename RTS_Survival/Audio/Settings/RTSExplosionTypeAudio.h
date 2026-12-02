// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

#include "RTSExplosionTypeAudio.generated.h"

class UAudioComponent;
class USoundAttenuation;
class USoundBase;
class USoundClass;
class USoundConcurrency;

/**
 * @brief How one kind of explosion sound is heard (URTSAudioDeveloperSettings > Explosion Audio): distance, voice cap,
 * voice priority and whether it skips the ducked SFX bus. Used by UGameExplosionsManager per ERTS_ExplosionType and by
 * UAmmoCookOffBehaviour for the cook-off loop. Unset attenuation / concurrency keep the caller's own.
 */
USTRUCT(BlueprintType)
struct FRTSExplosionTypeAudio
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Explosion Audio")
	TSoftObjectPtr<USoundAttenuation> Attenuation;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Explosion Audio")
	TSoftObjectPtr<USoundConcurrency> Concurrency;

	/** Voice priority (0-100). 100 = the engine drops every other sound first when it runs out of voices. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Explosion Audio", meta=(ClampMin="0.0", ClampMax="100.0"))
	float Priority = 100.f;

	/** Play on the Unducked sound class (Explosion Audio > UnduckedSoundClass) instead of the cue's own class. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Explosion Audio")
	bool bUnducked = true;
};

/** Loaded form of FRTSExplosionTypeAudio, kept alive by its owner. */
USTRUCT()
struct FRTSLoadedExplosionAudio
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<USoundAttenuation> Attenuation = nullptr;

	UPROPERTY()
	TObjectPtr<USoundConcurrency> Concurrency = nullptr;

	// Null keeps the cue's own sound class.
	UPROPERTY()
	TObjectPtr<USoundClass> SoundClassOverride = nullptr;

	float Priority = 100.f;
	bool bIsConfigured = false;
};

namespace RTSExplosionAudio
{
	/** @return The settings loaded (soft pointers resolved); bIsConfigured is false when Settings sets nothing. */
	RTS_SURVIVAL_API FRTSLoadedExplosionAudio Load(const FRTSExplosionTypeAudio& Settings);

	/**
	 * @brief Applies priority and sound class to an audio component before it plays; attenuation / concurrency only
	 * when the loaded settings have them.
	 * @param AudioComponent Not yet playing.
	 * @param Audio Loaded explosion audio settings.
	 */
	RTS_SURVIVAL_API void ApplyToComponent(UAudioComponent& AudioComponent, const FRTSLoadedExplosionAudio& Audio);

	/**
	 * @brief Plays a one-shot explosion sound with its type's distance, voice cap, priority and sound class.
	 * @param World World to play in.
	 * @param Sound The explosion sound.
	 * @param Location Where it plays.
	 * @param Audio Loaded settings for this explosion type.
	 * @param FallbackAttenuation Used when the type has no attenuation of its own.
	 * @param FallbackConcurrency Used when the type has no concurrency of its own.
	 */
	RTS_SURVIVAL_API void PlayAtLocation(UWorld* World, USoundBase* Sound, const FVector& Location,
	                                     const FRTSLoadedExplosionAudio& Audio,
	                                     USoundAttenuation* FallbackAttenuation,
	                                     USoundConcurrency* FallbackConcurrency);
}
