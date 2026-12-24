// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderPlayerScreen.h"

#include "Engine/World.h"
#include "RTS_Survival/Game/RTSGameInstance/RTSGameInstance.h"
#include "RTS_Survival/Missions/MissionWidgets/W_MissionTimer.h"
#include "RTS_Survival/Music/RTSMusicManager/RTSMusicManager.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

namespace WorldBuilderPlayerScreenPrivate
{
	// Below the films of a mission, where Berlin has its clocks.
	constexpr int32 ClockZOrder = 5;

	/** @return The clock of the missions, or null. The co-op map of Berlin names it too, so it is always in the game. */
	UW_MissionTimer* CreateClock(const UWorld& World)
	{
		constexpr auto ClassPath = TEXT("/Game/RTS_Survival/Blueprints/Missions/MissionUI/W_BP_MissionTimer.W_BP_MissionTimer_C");
		UClass* const ClockClass = LoadClass<UW_MissionTimer>(nullptr, ClassPath);
		ACPPController* const Controller = FRTS_Statics::GetRTSController(&World);
		return ClockClass && IsValid(Controller) ? CreateWidget<UW_MissionTimer>(Controller, ClockClass) : nullptr;
	}

	/** The clock reads marks like <b>; the words of a map maker have none. */
	FText MakePlain(const FString& Text)
	{
		return FText::FromString(Text.Replace(TEXT("&"), TEXT("&amp;")).Replace(TEXT("<"), TEXT("&lt;")).Replace(TEXT(">"), TEXT("&gt;")));
	}

	URTSMusicManager* GetMusicManager(const UWorld& World)
	{
		const URTSGameInstance* const Game = FRTS_Statics::GetRTSGameInstance(&World);
		URTSMusicManager* const Music = IsValid(Game) ? Game->GetMusicManager() : nullptr;
		return IsValid(Music) && Music->GetCanPlayMusic() ? Music : nullptr;
	}

	ERTSMusicType GetGameMusic(const EWorldBuilderMusic Music)
	{
		switch (Music)
		{
		case EWorldBuilderMusic::Calm: return ERTSMusicType::PostApoNotDesert;
		case EWorldBuilderMusic::Combat: return ERTSMusicType::CombatLoop;
		case EWorldBuilderMusic::OrchestraTension: return ERTSMusicType::TensionOrchestra;
		case EWorldBuilderMusic::OrchestraCombat: return ERTSMusicType::CombatOrchestra;
		default: return ERTSMusicType::TensionLoop;
		}
	}
}

void FWorldBuilderPlayerScreen::ShowCountdown(const UWorld& World, const FString& Text, const int32 Seconds)
{
	using namespace WorldBuilderPlayerScreenPrivate;
	HideCountdown();
	if (Seconds <= 0)
	{
		return;
	}
	UW_MissionTimer* const Clock = CreateClock(World);
	if (not IsValid(Clock))
	{
		RTSFunctionLibrary::ReportError(TEXT("Custom mission: a trigger could not show its countdown."));
		return;
	}
	Clock->SetVisibility(ESlateVisibility::HitTestInvisible);
	Clock->AddToViewport(ClockZOrder);
	Clock->InitMissionTimer(MakePlain(Text), static_cast<float>(Seconds), FMissionTimerLifetimeSettings());
	M_Countdown = Clock;
}

void FWorldBuilderPlayerScreen::HideCountdown()
{
	if (M_Countdown.IsValid())
	{
		M_Countdown->RemoveFromParent();
	}
	M_Countdown.Reset();
}

void FWorldBuilderPlayerScreen::PlayMusic(const UWorld& World, const EWorldBuilderMusic Music)
{
	using namespace WorldBuilderPlayerScreenPrivate;
	URTSMusicManager* const Manager = GetMusicManager(World);
	const ERTSMusicType Type = GetGameMusic(Music);
	if (not Manager || not Manager->GetHasTracksForType(Type))
	{
		return;
	}
	if (not M_MusicBefore.IsSet())
	{
		M_MusicBefore = Manager->GetCurrentMusicType();
	}
	constexpr bool bFades = true;
	Manager->PlayNewMusicTracks(Type, bFades);
}

void FWorldBuilderPlayerScreen::StopMusic(const UWorld& World)
{
	URTSMusicManager* const Manager = WorldBuilderPlayerScreenPrivate::GetMusicManager(World);
	if (not Manager || not M_MusicBefore.IsSet())
	{
		return;
	}
	const ERTSMusicType Before = M_MusicBefore.GetValue();
	M_MusicBefore.Reset();
	if (Manager->GetIsDynamicMusicEnabled())
	{
		Manager->ReleaseScriptedMusic();
		return;
	}
	if (Before == ERTSMusicType::None)
	{
		Manager->StopMusic();
		return;
	}
	constexpr bool bFades = true;
	Manager->PlayNewMusicTracks(Before, bFades);
}
