// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderFilmShow.h"

#include "Components/AudioComponent.h"
#include "Containers/Ticker.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderSoundList.h"
#include "Sound/SoundBase.h"
#include "W_WorldBuilderFilmTitles.h"

namespace WorldBuilderFilmShowPrivate
{
	constexpr float Silent = 0.f;
	constexpr float NormalPitch = 1.f;
	constexpr bool bPersistsAcrossLevels = false;
	constexpr bool bAutoDestroy = false;

	TSharedPtr<FStreamableHandle> LoadSounds(const TArray<FWorldBuilderFilmClip>& Clips, const float FilmSeconds)
	{
		const UWorldBuilderSoundList* const List = UWorldBuilderSoundList::Get();
		if (not IsValid(List))
		{
			return nullptr;
		}
		TArray<FSoftObjectPath> Paths;
		for (const FWorldBuilderFilmClip& Clip : Clips)
		{
			if (not Clip.GetIsHeard() || not (Clip.Start >= 0.f && Clip.Start < FilmSeconds))
			{
				continue;
			}
			const FWorldBuilderSound* const Entry = List->Find(Clip.SoundId);
			if (Entry && not Entry->Sound.IsNull())
			{
				Paths.AddUnique(Entry->Sound.ToSoftObjectPath());
			}
		}
		return Paths.IsEmpty() ? nullptr : UAssetManager::GetStreamableManager().RequestAsyncLoad(MoveTemp(Paths));
	}

	void DestroySound(UAudioComponent* const Sound, const float FadeSeconds)
	{
		if (not IsValid(Sound))
		{
			return;
		}
		if (FadeSeconds <= 0.f || not Sound->IsPlaying())
		{
			Sound->DestroyComponent();
			return;
		}
		Sound->bAutoDestroy = true;
		Sound->FadeOut(FadeSeconds, Silent);
		// A paused or unavailable audio device may never report that the fade finished.
		const TWeakObjectPtr<UAudioComponent> WeakSound(Sound);
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([WeakSound](const float)
		{
			if (UAudioComponent* const Component = WeakSound.Get())
			{
				Component->DestroyComponent();
			}
			return false;
		}), FadeSeconds);
	}
}

void UWorldBuilderFilmShow::Begin(UWorld& World, const TArray<FWorldBuilderFilmClip>& Clips, const float FilmSeconds,
                                 FWorldBuilderFilmStage Stage)
{
	End(0.f);
	M_World = &World;
	M_Stage = MoveTemp(Stage);
	M_Cues.Begin(Clips, FilmSeconds);
	bM_IsShowing = true;
	if (World.GetAudioDeviceRaw() && not Clips.IsEmpty())
	{
		M_LoadedSounds = WorldBuilderFilmShowPrivate::LoadSounds(Clips, M_Cues.GetFilmSeconds());
	}
}

void UWorldBuilderFilmShow::ShowAt(const float Seconds, const bool bIsPlaying)
{
	if (not bM_IsShowing)
	{
		return;
	}
	const FWorldBuilderFilmStep Step = M_Cues.Advance(Seconds, bIsPlaying);
	for (const int32 Clip : Step.Stops)
	{
		StopSound(Clip, 0.f);
	}
	for (const FWorldBuilderFilmStep::FStart& Start : Step.Starts)
	{
		StartSound(Start.Clip, Start.SoundSeconds);
	}
	const TArray<FWorldBuilderFilmClip>& Clips = M_Cues.GetClips();
	for (const int32 Index : Step.Effects)
	{
		if (not Clips.IsValidIndex(Index))
		{
			continue;
		}
		FWorldBuilderFilmClip Effect = Clips[Index];
		if (Effect.Effect == EWorldBuilderFilmEffect::Fire)
		{
			Effect.Seconds = FMath::Min(Effect.Seconds, M_Cues.GetFilmSeconds() - Seconds);
		}
		DoEffect(Effect);
	}
	const bool bInFilm = FMath::IsFinite(Seconds) && Seconds >= 0.f && Seconds < M_Cues.GetFilmSeconds();
	if (UW_WorldBuilderFilmTitles* const Titles = M_Stage.Titles.Get())
	{
		if (bInFilm)
		{
			Titles->ShowAt(Clips, Seconds);
		}
		else
		{
			Titles->HideAll();
		}
	}
	UpdateLoudness(Seconds);
	UpdateLight(bInFilm ? Seconds : -1.f);
}

void UWorldBuilderFilmShow::End(const float FadeSeconds)
{
	bM_IsShowing = false;
	const float Fade = FMath::IsFinite(FadeSeconds) ? FMath::Max(0.f, FadeSeconds) : 0.f;
	for (const int32 Index : M_Cues.End())
	{
		StopSound(Index, Fade);
	}
	if (UW_WorldBuilderFilmTitles* const Titles = M_Stage.Titles.Get())
	{
		Titles->HideAll();
	}
	if (bM_HasOwnLight && M_Stage.ResetLight)
	{
		M_Stage.ResetLight();
	}
	if (bM_HasMusic && M_Stage.QuietMusic)
	{
		M_Stage.QuietMusic(false);
	}
	bM_HasOwnLight = false;
	bM_HasMusic = false;
	M_Stage = {};
	M_World.Reset();
	M_LoadedSounds.Reset();
	M_LightBefore.Reset();
}

void UWorldBuilderFilmShow::BeginDestroy()
{
	const UObject* const Owner = GetOuter();
	if (not IsValid(Owner) || Owner->IsUnreachable())
	{
		M_Stage = {};
	}
	End(0.f);
	Super::BeginDestroy();
}

void UWorldBuilderFilmShow::StartSound(const int32 Clip, const float SoundSeconds)
{
	using namespace WorldBuilderFilmShowPrivate;
	UWorld* const World = M_World.Get();
	const TArray<FWorldBuilderFilmClip>& Clips = M_Cues.GetClips();
	if (not IsValid(World) || not World->GetAudioDeviceRaw() || not Clips.IsValidIndex(Clip) || not FMath::IsFinite(SoundSeconds))
	{
		return;
	}
	const UWorldBuilderSoundList* const List = UWorldBuilderSoundList::Get();
	const FWorldBuilderSound* const Entry = IsValid(List) ? List->Find(Clips[Clip].SoundId) : nullptr;
	if (not Entry || Entry->Sound.IsNull())
	{
		return;
	}
	const bool bHasLength = FMath::IsFinite(Entry->Seconds) && Entry->Seconds > 0.f;
	if (bHasLength && not Entry->bLoops && SoundSeconds >= Entry->Seconds)
	{
		return;
	}
	USoundBase* const Loaded = Entry->Sound.Get();
	USoundBase* const Sound = IsValid(Loaded) ? Loaded : Entry->Sound.LoadSynchronous();
	if (not IsValid(Sound))
	{
		return;
	}
	const float Offset = bHasLength && Entry->bLoops ? FMath::Fmod(SoundSeconds, Entry->Seconds) : SoundSeconds;
	const FWorldBuilderFilmClip& Piece = Clips[Clip];
	const float TrimStart = FMath::IsFinite(Piece.SoundOffset) ? FMath::Max(0.f, Piece.SoundOffset) : 0.f;
	const float TimelineSeconds = Piece.Start + (SoundSeconds - TrimStart);
	const float Loudness = WorldBuilderFilmClips::GetLoudness(Clips, Clip, TimelineSeconds);
	// Keep the asset's sound class so the player's volume sliders still apply.
	UAudioComponent* const Component = UGameplayStatics::CreateSound2D(World, Sound, Loudness, NormalPitch, Offset,
	                                                                  nullptr, bPersistsAcrossLevels, bAutoDestroy);
	if (not IsValid(Component))
	{
		return;
	}
	Component->Play(Offset);
	if (not Component->IsPlaying())
	{
		Component->DestroyComponent();
		return;
	}
	M_Sounds.Add(Clip, Component);
	if (Clips[Clip].Track == EWorldBuilderFilmTrack::Music && not bM_HasMusic && M_Stage.QuietMusic)
	{
		bM_HasMusic = true;
		M_Stage.QuietMusic(true);
	}
}

void UWorldBuilderFilmShow::StopSound(const int32 Clip, const float FadeSeconds)
{
	TObjectPtr<UAudioComponent> Sound;
	M_Sounds.RemoveAndCopyValue(Clip, Sound);
	WorldBuilderFilmShowPrivate::DestroySound(Sound.Get(), FadeSeconds);
}

void UWorldBuilderFilmShow::UpdateLoudness(const float Seconds)
{
	for (auto Sound = M_Sounds.CreateIterator(); Sound; ++Sound)
	{
		UAudioComponent* const Component = Sound.Value().Get();
		if (not IsValid(Component) || not Component->IsPlaying())
		{
			Sound.RemoveCurrent();
			WorldBuilderFilmShowPrivate::DestroySound(Component, 0.f);
			continue;
		}
		const float Loudness = WorldBuilderFilmClips::GetLoudness(M_Cues.GetClips(), Sound.Key(), Seconds);
		if (Component->VolumeMultiplier != Loudness)
		{
			Component->SetVolumeMultiplier(Loudness);
		}
	}
}

void UWorldBuilderFilmShow::UpdateLight(const float Seconds)
{
	const TArray<FWorldBuilderFilmClip>& Clips = M_Cues.GetClips();
	const bool bHasLight = Clips.ContainsByPredicate([Seconds](const FWorldBuilderFilmClip& Clip)
	{
		return Clip.Start >= 0.f && Clip.Start <= Seconds && FMath::IsFinite(Clip.GetEnd()) && Clip.GetEnd() > Clip.Start
			&& Clip.Track == EWorldBuilderFilmTrack::World
			&& (Clip.Effect == EWorldBuilderFilmEffect::Light || Clip.Effect == EWorldBuilderFilmEffect::Fog);
	});
	if (bHasLight && M_Stage.GetLight && M_Stage.ShowLight)
	{
		if (not M_LightBefore.IsSet())
		{
			// Trigger changes keep running behind the film and become visible when the layer is removed.
			M_LightBefore = M_Stage.GetLight();
		}
		M_Stage.ShowLight(WorldBuilderFilmClips::GetLightAt(Clips, M_LightBefore.GetValue(), Seconds));
		bM_HasOwnLight = true;
		return;
	}
	if (bM_HasOwnLight && M_Stage.ResetLight)
	{
		M_Stage.ResetLight();
	}
	M_LightBefore.Reset();
	bM_HasOwnLight = false;
}

void UWorldBuilderFilmShow::DoEffect(const FWorldBuilderFilmClip& Clip) const
{
	if (Clip.Effect == EWorldBuilderFilmEffect::Shake && M_Stage.Shake)
	{
		M_Stage.Shake();
		return;
	}
	const bool bShowsAtPlace = Clip.Effect == EWorldBuilderFilmEffect::Explosion
		|| (Clip.Effect == EWorldBuilderFilmEffect::Fire && Clip.Seconds > 0.f);
	if (bShowsAtPlace && M_Stage.ShowEffect)
	{
		M_Stage.ShowEffect(Clip);
	}
}
