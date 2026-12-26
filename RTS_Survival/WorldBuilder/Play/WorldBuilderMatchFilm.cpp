// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderMatchFilm.h"

#include "Engine/World.h"
#include "Misc/App.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderTerrain.h"
#include "W_WorldBuilderFilmTitles.h"
#include "WorldBuilderAtmosphere.h"
#include "WorldBuilderFilmShow.h"
#include "WorldBuilderFilms.h"
#include "WorldBuilderIntro.h"
#include "WorldBuilderMissionSubsystem.h"
#include "WorldBuilderPlaySubsystem.h"

#include <cmath>

namespace WorldBuilderMatchFilmPrivate
{
	// Above the camera tour at 6 and below the skip prompt at 8.
	constexpr int32 TitlesZOrder = 7;
	constexpr float CancelFadeSeconds = 0.2f;

	UW_WorldBuilderFilmTitles* MakeTitles(UWorld& World)
	{
		if (not FApp::CanEverRender() || not World.GetGameViewport())
		{
			return nullptr;
		}
		ACPPController* const Controller = FRTS_Statics::GetRTSController(&World);
		if (not IsValid(Controller))
		{
			return nullptr;
		}
		UW_WorldBuilderFilmTitles* const Titles = CreateWidget<UW_WorldBuilderFilmTitles>(Controller);
		if (not IsValid(Titles))
		{
			return nullptr;
		}
		Titles->SetVisibility(ESlateVisibility::HitTestInvisible);
		Titles->AddToViewport(TitlesZOrder);
		return Titles;
	}

	FWorldBuilderMapLook* FindLook(const TWeakObjectPtr<UWorld>& World)
	{
		const UWorld* const Match = World.Get();
		UWorldBuilderPlaySubsystem* const Play = IsValid(Match) ? Match->GetSubsystem<UWorldBuilderPlaySubsystem>() : nullptr;
		return IsValid(Play) ? &Play->GetMapLook() : nullptr;
	}

	FWorldBuilderPlayerScreen* FindScreen(const TWeakObjectPtr<UWorld>& World)
	{
		const UWorld* const Match = World.Get();
		UWorldBuilderMissionSubsystem* const Mission = IsValid(Match) ? Match->GetSubsystem<UWorldBuilderMissionSubsystem>() : nullptr;
		return IsValid(Mission) ? &Mission->GetScreen() : nullptr;
	}

	void ShowEffect(const UWorld& World, const FWorldBuilderFilmClip& Clip)
	{
		const UWorldBuilderPlaySubsystem* const Play = World.GetSubsystem<UWorldBuilderPlaySubsystem>();
		const UWorldBuilderTerrain* const Terrain = IsValid(Play) ? Play->GetTerrain() : nullptr;
		if (not IsValid(Terrain))
		{
			return;
		}
		const FVector Place(Clip.Position, Terrain->GetGroundZ(FVector(Clip.Position, 0.0)));
		if (Clip.Effect == EWorldBuilderFilmEffect::Explosion)
		{
			WorldBuilderAtmosphere::ShowExplosion(World, Place, Clip.ExplosionSize);
			return;
		}
		if (Clip.Effect == EWorldBuilderFilmEffect::Fire)
		{
			WorldBuilderAtmosphere::ShowFire(World, Place, Clip.FireSize, Clip.Seconds);
		}
	}

	FWorldBuilderFilmStage MakeStage(UWorld& World, UW_WorldBuilderFilmTitles* const Titles)
	{
		const TWeakObjectPtr<UWorld> WeakWorld(&World);
		FWorldBuilderFilmStage Stage;
		Stage.GetLight = [WeakWorld]
		{
			const FWorldBuilderMapLook* const Look = FindLook(WeakWorld);
			return Look ? Look->GetLight() : FWorldBuilderLighting();
		};
		Stage.ShowLight = [WeakWorld](const FWorldBuilderLighting& Lighting)
		{
			if (FWorldBuilderMapLook* const Look = FindLook(WeakWorld))
			{
				Look->SetFilmLighting(Lighting);
			}
		};
		Stage.ResetLight = [WeakWorld]
		{
			if (FWorldBuilderMapLook* const Look = FindLook(WeakWorld))
			{
				Look->ResetFilmLighting();
			}
		};
		Stage.ShowEffect = [WeakWorld](const FWorldBuilderFilmClip& Clip)
		{
			if (const UWorld* const Match = WeakWorld.Get())
			{
				ShowEffect(*Match, Clip);
			}
		};
		Stage.Shake = [WeakWorld]
		{
			if (FWorldBuilderPlayerScreen* const Screen = FindScreen(WeakWorld))
			{
				Screen->ShakeDuringFilm(*WeakWorld.Get());
			}
		};
		Stage.QuietMusic = [WeakWorld](const bool bIsQuiet)
		{
			if (FWorldBuilderPlayerScreen* const Screen = FindScreen(WeakWorld))
			{
				Screen->QuietFilmMusic(*WeakWorld.Get(), bIsQuiet);
			}
		};
		Stage.Titles = Titles;
		return Stage;
	}
}

FWorldBuilderMatchFilm::FWorldBuilderMatchFilm() = default;

FWorldBuilderMatchFilm::~FWorldBuilderMatchFilm()
{
	Stop();
}

FWorldBuilderFilm FWorldBuilderMatchFilm::MakeFlight(const FWorldBuilderMission& Map, const int32 Flight,
                                                    const TFunctionRef<double(const FVector2D&)> GetGroundZ)
{
	FWorldBuilderFilm Film;
	if (Flight < 0 || Flight > WorldBuilderShotLimits::MaxFlight)
	{
		return Film;
	}
	const TArray<FWorldBuilderShot> Shots = WorldBuilderShots::ListFlight(Map.Shots, Flight);
	Film.Shots = WorldBuilderIntro::MakeTour(Shots, GetGroundZ);
	Film.Clips = WorldBuilderFilmClips::ListFilm(Map.FilmClips, Flight);
	Film.OwnSounds = Map.OwnSounds;
	Film.ShotSeconds = WorldBuilderIntro::GetShotSeconds(Film.Shots);
	return Film;
}

void FWorldBuilderMatchFilm::Begin(UWorld& World, UWorldBuilderKeepHQMission& Mission, const FWorldBuilderFilm& Film)
{
	End();
	if (Film.Clips.IsEmpty() || not FMath::IsFinite(Film.ShotSeconds) || Film.ShotSeconds <= 0.f || not Mission.GetIsCameraTourPlaying())
	{
		return;
	}
	M_World = &World;
	M_Mission = &Mission;
	M_ShotSeconds = Film.ShotSeconds;
	M_Titles.Reset(WorldBuilderMatchFilmPrivate::MakeTitles(World));
	M_Show.Reset(NewObject<UWorldBuilderFilmShow>(&World));
	M_Show->Begin(World, Film.Clips, Film.OwnSounds, Film.ShotSeconds, WorldBuilderMatchFilmPrivate::MakeStage(World, M_Titles.Get()));
	Tick(0.f);
}

void FWorldBuilderMatchFilm::End()
{
	EndWithFade(WorldBuilderMatchFilmPrivate::CancelFadeSeconds);
}

void FWorldBuilderMatchFilm::Stop()
{
	EndWithFade(0.f);
}

void FWorldBuilderMatchFilm::EndWithFade(const float FadeSeconds)
{
	if (UWorldBuilderFilmShow* const Show = M_Show.Get())
	{
		Show->End(FadeSeconds);
		M_Show.Reset();
	}
	if (UW_WorldBuilderFilmTitles* const Titles = M_Titles.Get())
	{
		Titles->RemoveFromParent();
		M_Titles.Reset();
	}
	if (FWorldBuilderPlayerScreen* const Screen = WorldBuilderMatchFilmPrivate::FindScreen(M_World))
	{
		Screen->StopFilmShake(*M_World.Get());
	}
	M_Mission.Reset();
	M_World.Reset();
	M_LastShownSeconds.Reset();
}

void FWorldBuilderMatchFilm::Tick(const float)
{
	UWorldBuilderFilmShow* const Show = M_Show.Get();
	if (not IsValid(Show))
	{
		return;
	}
	const UWorldBuilderKeepHQMission* const Mission = M_Mission.Get();
	if (not IsValid(Mission) || not Mission->GetIsCameraTourPlaying())
	{
		End();
		return;
	}
	const UWorld* const World = M_World.Get();
	if (World && World->IsPaused())
	{
		// The camera uses real time. Restart sounds at its new position when the match resumes.
		if (M_LastShownSeconds)
		{
			Show->ShowAt(*M_LastShownSeconds, false);
			M_LastShownSeconds.Reset();
		}
		return;
	}
	bool bWasSkipped = false;
	const float Seconds = Mission->GetCameraTourSeconds(&bWasSkipped);
	if (Seconds >= M_ShotSeconds)
	{
		BeginReturn(*Show, Seconds, bWasSkipped);
		return;
	}
	if (Seconds >= 0.f)
	{
		Show->ShowAt(Seconds, true);
		M_LastShownSeconds = Seconds;
	}
}

void FWorldBuilderMatchFilm::BeginReturn(UWorldBuilderFilmShow& Show, const float Seconds, const bool bWasSkipped)
{
	if (not bWasSkipped)
	{
		// Catch effects between the last frame and the cut while the running sounds can still fade.
		Show.ShowAt(std::nextafter(M_ShotSeconds, 0.f), true);
	}
	const float ReturnElapsed = Seconds - M_ShotSeconds;
	EndWithFade(FMath::Max(0.f, FMissionCameraTourSettings().ReturnSeconds - ReturnElapsed));
}

TStatId FWorldBuilderMatchFilm::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(FWorldBuilderMatchFilm, STATGROUP_Tickables);
}

bool FWorldBuilderMatchFilm::IsTickable() const
{
	return M_Show.Get() != nullptr;
}

UWorld* FWorldBuilderMatchFilm::GetTickableGameObjectWorld() const
{
	return M_World.Get();
}
