// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderFilmPreview.h"

#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderSoundList.h"
#include "RTS_Survival/WorldBuilder/Play/W_WorldBuilderFilmTitles.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderFilmShow.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderLight.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderTerrain.h"
#include "WorldBuilderEditor.h"

namespace WorldBuilderFilmPreviewPrivate
{
	// How long an explosion is allowed to go on when its piece is shorter.
	constexpr float LeastEffectSeconds = 6.f;
	constexpr float ShakePart = 0.006f;
	constexpr float ShakesPerSecond = 11.f;
	constexpr float SideShakesPerSecond = 13.7f;

	bool GetIsShake(const FWorldBuilderFilmClip& Clip)
	{
		return Clip.Track == EWorldBuilderFilmTrack::World && Clip.Effect == EWorldBuilderFilmEffect::Shake;
	}
}

void UWorldBuilderFilmPreview::InitPreview(UWorldBuilderEditor& Editor, UW_WorldBuilderFilmTitles* const Titles)
{
	M_Editor = &Editor;
	M_Titles = Titles;
	M_Show = NewObject<UWorldBuilderFilmShow>(this);
}

void UWorldBuilderFilmPreview::SetFilm(const int32 Film)
{
	if (not IsValid(M_Editor) || not M_Editor->GetIsReady())
	{
		return;
	}
	const FWorldBuilderMission& Mission = M_Editor->GetDocument()->Mission;
	TArray<FWorldBuilderShot> Shots = WorldBuilderShots::ListFlight(Mission.Shots, Film);
	TArray<FWorldBuilderFilmClip> Clips = WorldBuilderFilmClips::ListFilm(Mission.FilmClips, Film);
	Clips.Append(WorldBuilderFilmClips::MakeCaptions(Shots));
	const UWorldBuilderFilmShow* const Show = M_Show;
	const bool bHasSamePieces = Clips == M_Clips && IsValid(Show) && Show->GetIsShowing();
	const float Seconds = WorldBuilderShots::GetTotalSeconds(Shots);
	const bool bHasSameLength = Seconds == M_FilmSeconds;
	M_Shots = MoveTemp(Shots);
	if (bHasSamePieces && bHasSameLength && Mission.OwnSounds == M_OwnSounds)
	{
		return;
	}
	M_Clips = MoveTemp(Clips);
	M_OwnSounds = Mission.OwnSounds;
	M_FilmSeconds = Seconds;
	Restart();
}

void UWorldBuilderFilmPreview::Restart()
{
	UWorld* const World = M_Editor->GetWorld();
	if (not IsValid(M_Show) || not IsValid(World))
	{
		return;
	}
	constexpr float AtOnce = 0.f;
	M_Show->End(AtOnce);
	FWorldBuilderFilmStage Stage;
	Stage.Titles = M_Titles;
	Stage.GetLight = [this] { return M_Editor->GetShownLighting(); };
	Stage.ShowLight = [this](const FWorldBuilderLighting& Lighting)
	{
		WorldBuilderLight::Apply(M_Editor->GetDefaultLight(), Lighting);
	};
	Stage.ResetLight = [this]
	{
		WorldBuilderLight::Apply(M_Editor->GetDefaultLight(), M_Editor->GetDocument()->Lighting);
	};
	Stage.ShowEffect = [this](const FWorldBuilderFilmClip& Clip) { ShowEffect(Clip); };
	M_Show->Begin(*World, M_Clips, M_OwnSounds, M_FilmSeconds, MoveTemp(Stage));
}

void UWorldBuilderFilmPreview::ShowAt(const float Seconds, const bool bIsPlaying)
{
	RemoveEffects(Seconds, bIsPlaying);
	if (IsValid(M_Show) && M_Show->GetIsShowing())
	{
		M_Show->ShowAt(Seconds, bIsPlaying);
	}
}

void UWorldBuilderFilmPreview::End(const float FadeSeconds)
{
	constexpr float NoTime = -1.f;
	constexpr bool bIsPlaying = false;
	RemoveEffects(NoTime, bIsPlaying);
	if (IsValid(M_Show))
	{
		M_Show->End(FadeSeconds);
	}
	M_Clips.Reset();
	M_OwnSounds.Reset();
}

TOptional<FWorldBuilderView> UWorldBuilderFilmPreview::GetViewAt(const float Seconds) const
{
	if (M_Shots.IsEmpty())
	{
		return TOptional<FWorldBuilderView>();
	}
	// A match comes over from where its camera is; here the film begins with its own first view.
	return WorldBuilderShots::GetViewAt(M_Shots, M_Shots[0].From, Seconds);
}

bool UWorldBuilderFilmPreview::GetIsCutBetween(const float From, const float To) const
{
	const int32 Before = WorldBuilderShots::FindShotAt(M_Shots, From);
	const int32 Now = WorldBuilderShots::FindShotAt(M_Shots, To);
	return To < From || (Before != Now && M_Shots.IsValidIndex(Now) && M_Shots[Now].BlendSeconds <= 0.f);
}

FVector2D UWorldBuilderFilmPreview::GetShake(const float Seconds) const
{
	using namespace WorldBuilderFilmPreviewPrivate;
	float Strength = 0.f;
	for (const FWorldBuilderFilmClip& Clip : M_Clips)
	{
		if (GetIsShake(Clip) && Seconds >= Clip.Start && Seconds < Clip.GetEnd())
		{
			Strength = FMath::Max(Strength, 1.f - (Seconds - Clip.Start) / Clip.Seconds);
		}
	}
	return FVector2D(FMath::Sin(Seconds * ShakesPerSecond * UE_TWO_PI), FMath::Cos(Seconds * SideShakesPerSecond * UE_TWO_PI))
		* Strength * ShakePart;
}

void UWorldBuilderFilmPreview::ShowEffect(const FWorldBuilderFilmClip& Clip)
{
	const UWorldBuilderSoundList* const List = UWorldBuilderSoundList::Get();
	const UWorldBuilderTerrain* const Terrain = M_Editor->GetTerrain();
	if (not IsValid(List) || not IsValid(Terrain) || not FApp::CanEverRender())
	{
		return;
	}
	const bool bIsFire = Clip.Effect == EWorldBuilderFilmEffect::Fire;
	UNiagaraSystem* const System = bIsFire ? List->LoadFire(static_cast<int32>(Clip.FireSize))
		                               : List->LoadExplosion(static_cast<int32>(Clip.ExplosionSize));
	if (not IsValid(System))
	{
		return;
	}
	const FVector Place(Clip.Position, Terrain->GetGroundZ(FVector(Clip.Position, 0.0)));
	UNiagaraComponent* const Shown = UNiagaraFunctionLibrary::SpawnSystemAtLocation(M_Editor->GetWorld(), System, Place);
	const float Seconds = bIsFire ? Clip.Seconds : FMath::Max(Clip.Seconds, WorldBuilderFilmPreviewPrivate::LeastEffectSeconds);
	M_Effects.Add({Shown, Clip.Start, Clip.Start + Seconds});
}

void UWorldBuilderFilmPreview::RemoveEffects(const float Seconds, const bool bIsPlaying)
{
	for (int32 Index = M_Effects.Num() - 1; Index >= 0; --Index)
	{
		const FWorldBuilderPreviewEffect& Shown = M_Effects[Index];
		if (bIsPlaying && Shown.Effect.IsValid() && Seconds >= Shown.Start && Seconds < Shown.End)
		{
			continue;
		}
		if (Shown.Effect.IsValid())
		{
			Shown.Effect->DestroyComponent();
		}
		M_Effects.RemoveAt(Index);
	}
}
