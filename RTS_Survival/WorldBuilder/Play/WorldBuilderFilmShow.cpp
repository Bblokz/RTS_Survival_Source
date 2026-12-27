// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderFilmShow.h"

#include "Components/AudioComponent.h"
#include "Containers/Ticker.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "Engine/World.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderSoundList.h"
#include "RTS_Survival/WorldBuilder/Sounds/WorldBuilderSoundFinder.h"
#include "W_WorldBuilderFilmTitles.h"

namespace WorldBuilderFilmShowPrivate
{
	constexpr float Silent = 0.f;
	TSharedPtr<FStreamableHandle> LoadSounds(const TArray<FWorldBuilderFilmClip>& Clips, const TArray<FWorldBuilderOwnSound>& OwnSounds,
	                                       const float FilmSeconds)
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
			const TOptional<FWorldBuilderFoundSound> Sound = WorldBuilderSoundFinder::Find(Clip.SoundId, List, OwnSounds);
			const FWorldBuilderSound* const Entry = Sound ? Sound->OfGame : nullptr;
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
			WorldBuilderSoundFinder::Stop(Sound);
			return;
		}
		Sound->bAutoDestroy = true;
		Sound->FadeOut(FadeSeconds, Silent);
		// A paused or unavailable audio device may never report that the fade finished.
		const TWeakObjectPtr<UAudioComponent> WeakSound(Sound);
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([WeakSound](const float)
		{
			WorldBuilderSoundFinder::Stop(WeakSound.Get());
			return false;
		}), FadeSeconds);
	}
}

void UWorldBuilderFilmShow::Begin(UWorld& World, const TArray<FWorldBuilderFilmClip>& Clips,
                                 const TArray<FWorldBuilderOwnSound>& OwnSounds, const float FilmSeconds, FWorldBuilderFilmStage Stage)
{
	End(0.f);
	M_World = &World;
	M_Stage = MoveTemp(Stage);
	M_Cues.Begin(Clips, FilmSeconds);
	M_OwnSounds = OwnSounds;
	bM_IsShowing = true;
	if (World.bAllowAudioPlayback && World.GetAudioDeviceRaw() && not Clips.IsEmpty())
	{
		M_LoadedSounds = WorldBuilderFilmShowPrivate::LoadSounds(Clips, M_OwnSounds, M_Cues.GetFilmSeconds());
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
			// Also after a slow frame it ends where the timeline says.
			Effect.Seconds = FMath::Min(Effect.GetEnd(), M_Cues.GetFilmSeconds()) - Seconds;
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
	M_OwnSounds.Reset();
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
	UWorld* const World = M_World.Get();
	const TArray<FWorldBuilderFilmClip>& Clips = M_Cues.GetClips();
	if (not IsValid(World) || not World->bAllowAudioPlayback || not World->GetAudioDeviceRaw() || not Clips.IsValidIndex(Clip)
		|| not FMath::IsFinite(SoundSeconds))
	{
		return;
	}
	const UWorldBuilderSoundList* const List = UWorldBuilderSoundList::Get();
	const TOptional<FWorldBuilderFoundSound> Sound = WorldBuilderSoundFinder::Find(Clips[Clip].SoundId, List, M_OwnSounds);
	if (not Sound)
	{
		return;
	}
	const FWorldBuilderFilmClip& Piece = Clips[Clip];
	const float TrimStart = FMath::IsFinite(Piece.SoundOffset) ? FMath::Max(0.f, Piece.SoundOffset) : 0.f;
	const float TimelineSeconds = Piece.Start + (SoundSeconds - TrimStart);
	const float Loudness = WorldBuilderFilmClips::GetLoudness(Clips, Clip, TimelineSeconds);
	UAudioComponent* const Component = WorldBuilderSoundFinder::Play(*World, *Sound, Loudness, SoundSeconds);
	if (not IsValid(Component))
	{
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
	const TArray<FWorldBuilderFilmClip>& Clips = M_Cues.GetClips();
	for (auto Sound = M_Sounds.CreateIterator(); Sound; ++Sound)
	{
		UAudioComponent* const Component = Sound.Value().Get();
		const int32 Index = Sound.Key();
		if (not IsValid(Component) || not Component->IsPlaying() || not Clips.IsValidIndex(Index))
		{
			Sound.RemoveCurrent();
			WorldBuilderFilmShowPrivate::DestroySound(Component, 0.f);
			continue;
		}
		const TOptional<FWorldBuilderFoundSound> Own = WorldBuilderSoundFinder::Find(Clips[Index].SoundId, nullptr, M_OwnSounds);
		const float Volume = Own ? Own->GetVolume() : 1.f;
		const float Loudness = WorldBuilderFilmClips::GetLoudness(Clips, Index, Seconds) * Volume;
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
		M_Stage.Shake(Clip.Seconds);
		return;
	}
	const bool bShowsAtPlace = Clip.Effect == EWorldBuilderFilmEffect::Explosion
		|| (Clip.Effect == EWorldBuilderFilmEffect::Fire && Clip.Seconds > 0.f);
	if (bShowsAtPlace && M_Stage.ShowEffect)
	{
		M_Stage.ShowEffect(Clip);
	}
}
