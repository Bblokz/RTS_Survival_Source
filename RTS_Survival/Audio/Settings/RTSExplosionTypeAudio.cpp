// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTSExplosionTypeAudio.h"

#include "AudioDevice.h"
#include "Components/AudioComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "RTS_Survival/Audio/Settings/RTSAudioDeveloperSettings.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundClass.h"
#include "Sound/SoundConcurrency.h"

FRTSLoadedExplosionAudio RTSExplosionAudio::Load(const FRTSExplosionTypeAudio& Settings)
{
	FRTSLoadedExplosionAudio Loaded;
	Loaded.Attenuation = Settings.Attenuation.LoadSynchronous();
	Loaded.Concurrency = Settings.Concurrency.LoadSynchronous();
	Loaded.Priority = FMath::Clamp(Settings.Priority, 0.f, MAX_SOUND_PRIORITY);
	if (Settings.bUnducked)
	{
		const URTSAudioDeveloperSettings* const AudioSettings = GetDefault<URTSAudioDeveloperSettings>();
		Loaded.SoundClassOverride = AudioSettings != nullptr ? AudioSettings->UnduckedSoundClass.LoadSynchronous() : nullptr;
	}
	Loaded.bIsConfigured = true;
	return Loaded;
}

void RTSExplosionAudio::ApplyToComponent(UAudioComponent& AudioComponent, const FRTSLoadedExplosionAudio& Audio)
{
	if (not Audio.bIsConfigured)
	{
		return;
	}
	AudioComponent.bOverridePriority = true;
	AudioComponent.Priority = Audio.Priority;
	if (IsValid(Audio.SoundClassOverride))
	{
		AudioComponent.SoundClassOverride = Audio.SoundClassOverride;
	}
	if (IsValid(Audio.Attenuation))
	{
		AudioComponent.AttenuationSettings = Audio.Attenuation;
	}
	if (IsValid(Audio.Concurrency))
	{
		AudioComponent.ConcurrencySet.Empty();
		AudioComponent.ConcurrencySet.Add(Audio.Concurrency);
	}
}

void RTSExplosionAudio::PlayAtLocation(UWorld* World, USoundBase* Sound, const FVector& Location,
                                       const FRTSLoadedExplosionAudio& Audio,
                                       USoundAttenuation* FallbackAttenuation,
                                       USoundConcurrency* FallbackConcurrency)
{
	if (not IsValid(World) || not IsValid(Sound) || GEngine == nullptr || not GEngine->UseSound()
		|| not World->bAllowAudioPlayback || World->IsNetMode(NM_DedicatedServer))
	{
		return;
	}
	// Built like UGameplayStatics::SpawnSoundAtLocation, but class and priority must be set before Play.
	FAudioDevice::FCreateComponentParams Params(World);
	Params.SetLocation(Location);
	Params.AttenuationSettings = IsValid(Audio.Attenuation) ? Audio.Attenuation.Get() : FallbackAttenuation;
	USoundConcurrency* const Concurrency = IsValid(Audio.Concurrency) ? Audio.Concurrency.Get() : FallbackConcurrency;
	if (Concurrency != nullptr)
	{
		Params.ConcurrencySet.Add(Concurrency);
	}
	UAudioComponent* const AudioComponent = FAudioDevice::CreateComponent(Sound, Params);
	if (not IsValid(AudioComponent))
	{
		// Out of hearing range (or audio off): nothing to play.
		return;
	}
	AudioComponent->SetWorldLocation(Location);
	AudioComponent->bAllowSpatialization = Params.ShouldUseAttenuation();
	AudioComponent->bIsUISound = not World->IsGameWorld();
	AudioComponent->bAutoDestroy = true;
	AudioComponent->bStopWhenOwnerDestroyed = false;
	ApplyToComponent(*AudioComponent, Audio);
	AudioComponent->Play(0.f);
}
