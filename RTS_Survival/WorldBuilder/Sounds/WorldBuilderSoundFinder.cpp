// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderSoundFinder.h"

#include "Components/AudioComponent.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "RTS_Survival/Audio/Settings/RTSAudioDeveloperSettings.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderSoundList.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundClass.h"
#include "WorldBuilderOwnSoundWave.h"

namespace WorldBuilderSoundFinderPrivate
{
	constexpr float Whole = 1.f;
	constexpr float NormalPitch = 1.f;
	constexpr bool bPersistsAcrossLevels = false;
	constexpr bool bAutoDestroy = false;

	ERTSAudioType GetAudioType(const EWorldBuilderFilmTrack Track)
	{
		switch (Track)
		{
		case EWorldBuilderFilmTrack::Voice: return ERTSAudioType::Announcer;
		case EWorldBuilderFilmTrack::Music: return ERTSAudioType::Music;
		default: return ERTSAudioType::SFXAndWeapons;
		}
	}

	USoundBase* GetSound(UWorld& World, const FWorldBuilderFoundSound& Sound, const float Offset)
	{
		if (Sound.Own)
		{
			return UWorldBuilderOwnSoundWave::Make(&World, *Sound.Own, Offset);
		}
		return Sound.OfGame ? Sound.OfGame->Sound.LoadSynchronous() : nullptr;
	}
}

FText FWorldBuilderFoundSound::GetName() const
{
	if (Own)
	{
		return FText::FromString(Own->Name);
	}
	return OfGame ? OfGame->Name : FText::GetEmpty();
}

float FWorldBuilderFoundSound::GetSeconds() const
{
	const float Seconds = Own ? Own->GetSeconds() : (OfGame ? OfGame->Seconds : 0.f);
	return FMath::IsFinite(Seconds) ? FMath::Max(0.f, Seconds) : 0.f;
}

bool FWorldBuilderFoundSound::GetLoops() const
{
	return OfGame && OfGame->bLoops;
}

const TArray<uint8>& FWorldBuilderFoundSound::GetPeaks() const
{
	static const TArray<uint8> Empty;
	if (Own && Own->Data)
	{
		return Own->Data->Peaks;
	}
	return OfGame ? OfGame->Peaks : Empty;
}

float FWorldBuilderFoundSound::GetVolume() const
{
	using namespace WorldBuilderSoundFinderPrivate;
	return Own && FMath::IsFinite(Own->Volume) ? FMath::Clamp(Own->Volume, 0.f, WorldBuilderFilmLimits::MaxVolume) : Whole;
}

TOptional<FWorldBuilderFoundSound> WorldBuilderSoundFinder::Find(const FString& Id, const UWorldBuilderSoundList* const Sounds,
                                                                const TArray<FWorldBuilderOwnSound>& OwnSounds)
{
	if (Id.IsEmpty())
	{
		return {};
	}
	if (const FWorldBuilderOwnSound* const Own = WorldBuilderOwnSounds::Find(OwnSounds, Id))
	{
		return FWorldBuilderFoundSound{nullptr, Own};
	}
	if (const FWorldBuilderSound* const OfGame = IsValid(Sounds) ? Sounds->Find(Id) : nullptr)
	{
		return FWorldBuilderFoundSound{OfGame, nullptr};
	}
	return {};
}

USoundClass* WorldBuilderSoundFinder::GetSoundClass(const EWorldBuilderFilmTrack Track)
{
	const URTSAudioDeveloperSettings* const Settings = GetDefault<URTSAudioDeveloperSettings>();
	const TSoftObjectPtr<USoundClass>* const SoundClass =
		Settings->SoundClassesByType.Find(WorldBuilderSoundFinderPrivate::GetAudioType(Track));
	return SoundClass ? SoundClass->LoadSynchronous() : nullptr;
}

UAudioComponent* WorldBuilderSoundFinder::Play(UWorld& World, const FWorldBuilderFoundSound& Sound, const float Loudness,
                                              const float FromSeconds)
{
	using namespace WorldBuilderSoundFinderPrivate;
	if (not World.bAllowAudioPlayback || not World.GetAudioDeviceRaw() || not FMath::IsFinite(Loudness)
		|| not FMath::IsFinite(FromSeconds) || FromSeconds < 0.f)
	{
		return nullptr;
	}
	const float Seconds = Sound.GetSeconds();
	const bool bLoops = Sound.GetLoops();
	if (Seconds > 0.f && not bLoops && FromSeconds >= Seconds)
	{
		return nullptr;
	}
	const float Offset = Seconds > 0.f && bLoops ? FMath::Fmod(FromSeconds, Seconds) : FromSeconds;
	USoundBase* const Playable = GetSound(World, Sound, Offset);
	if (not IsValid(Playable))
	{
		return nullptr;
	}
	// Imported sounds seek in the decoder before entering the mixer.
	const float StartTime = Sound.Own ? 0.f : Offset;
	const float Volume = FMath::Max(0.f, Loudness) * Sound.GetVolume();
	UAudioComponent* const Component = UGameplayStatics::CreateSound2D(&World, Playable, Volume, NormalPitch, StartTime,
	                                                                  nullptr, bPersistsAcrossLevels, bAutoDestroy);
	if (not IsValid(Component))
	{
		return nullptr;
	}
	// The camera tour stops while the match is paused.
	Component->bIsUISound = false;
	// The owner is the world, see Stop.
	Component->bStopWhenOwnerDestroyed = true;
	Component->Play(StartTime);
	if (not Component->IsPlaying())
	{
		Component->DestroyComponent();
		return nullptr;
	}
	return Component;
}

void WorldBuilderSoundFinder::Stop(UAudioComponent* const Sound)
{
	if (not IsValid(Sound))
	{
		return;
	}
	Sound->Stop();
	Sound->DestroyComponent();
}
