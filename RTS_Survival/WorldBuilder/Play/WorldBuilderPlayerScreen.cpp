// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderPlayerScreen.h"

#include "Camera/CameraModifier_CameraShake.h"
#include "Camera/CameraShakeBase.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/AudioComponent.h"
#include "Engine/World.h"
#include "RTS_Survival/Camera/Settings/RTSCameraShakeDeveloperSettings.h"
#include "RTS_Survival/Game/RTSGameInstance/RTSGameInstance.h"
#include "RTS_Survival/Game/UserSettings/RTSGameUserSettings.h"
#include "RTS_Survival/Missions/MissionWidgets/W_MissionTimer.h"
#include "RTS_Survival/Music/DynamicMusic/RTSDynamicMusicSubsystem.h"
#include "RTS_Survival/Music/RTSMusicManager/RTSMusicManager.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Subsystems/CameraShakeSubsystem/RTSCameraShakeSubsystem.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderTrigger.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderVariable.h"
#include "TimerManager.h"
#include "WorldBuilderPlainText.h"
#include "WorldBuilderShownTimer.h"

namespace WorldBuilderPlayerScreenPrivate
{
	// Below the films of a mission, where Berlin has its clocks.
	constexpr int32 ClockZOrder = 5;
	// So that a trigger that repeats cannot take the interface away for good.
	constexpr double SecondsBetweenHolds = 5.0;

	/** @return The clock of the missions, or null. The co-op map of Berlin names it too, so it is always in the game. */
	UW_MissionTimer* CreateClock(const UWorld& World)
	{
		constexpr auto ClassPath = TEXT("/Game/RTS_Survival/Blueprints/Missions/MissionUI/W_BP_MissionTimer.W_BP_MissionTimer_C");
		UClass* const ClockClass = LoadClass<UW_MissionTimer>(nullptr, ClassPath);
		ACPPController* const Controller = FRTS_Statics::GetRTSController(&World);
		return ClockClass && IsValid(Controller) ? CreateWidget<UW_MissionTimer>(Controller, ClockClass) : nullptr;
	}

	URTSMusicManager* GetMusicManager(const UWorld& World)
	{
		const URTSGameInstance* const Game = FRTS_Statics::GetRTSGameInstance(&World);
		URTSMusicManager* const Music = IsValid(Game) ? Game->GetMusicManager() : nullptr;
		return IsValid(Music) && Music->GetCanPlayMusic() ? Music : nullptr;
	}

	UAudioComponent* GetMusicComponent(const UWorld& World)
	{
		const URTSMusicManager* const Manager = GetMusicManager(World);
		// The manager reuses it as scripted, battle and victory tracks change.
		return Manager ? Manager->GetMusicComponent() : nullptr;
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
	Clock->InitMissionTimer(WorldBuilderPlainText::Make(Text), static_cast<float>(Seconds), FMissionTimerLifetimeSettings());
	M_Countdown = Clock;
	FadeClocks();
}

void FWorldBuilderPlayerScreen::FadeClocks() const
{
	// They go on counting while the interface is hidden.
	const float Opacity = bM_IsHoldingView || bM_HasFilm ? 0.f : 1.f;
	if (M_Countdown.IsValid())
	{
		M_Countdown->SetRenderOpacity(Opacity);
	}
	for (const TPair<int32, FClock>& Clock : M_Clocks)
	{
		if (Clock.Value.Widget.IsValid())
		{
			Clock.Value.Widget->SetRenderOpacity(Opacity);
		}
	}
}

void FWorldBuilderPlayerScreen::ShowTimers(const UWorld& World, const TArray<FWorldBuilderShownTimer>& Timers)
{
	for (auto Clock = M_Clocks.CreateIterator(); Clock; ++Clock)
	{
		if (Timers.ContainsByPredicate([&Clock](const FWorldBuilderShownTimer& Timer) { return Timer.Id == Clock.Key(); }))
		{
			continue;
		}
		if (Clock.Value().Widget.IsValid())
		{
			Clock.Value().Widget->RemoveFromParent();
		}
		Clock.RemoveCurrent();
	}
	for (const FWorldBuilderShownTimer& Timer : Timers)
	{
		UW_MissionTimer* const Widget = FindOrAddClock(World, Timer.Id);
		const FString Text = WorldBuilderVariables::GetClock(Timer.Seconds);
		FClock& Clock = M_Clocks.FindOrAdd(Timer.Id);
		if (IsValid(Widget) && (Clock.Text != Text || not Clock.Title.Equals(Timer.Title, ESearchCase::CaseSensitive)))
		{
			Clock.Text = Text;
			Clock.Title = Timer.Title;
			Widget->SetTimerDisplay(WorldBuilderPlainText::Make(Timer.Title), FText::FromString(Text));
		}
	}
}

UW_MissionTimer* FWorldBuilderPlayerScreen::FindOrAddClock(const UWorld& World, const int32 Timer)
{
	using namespace WorldBuilderPlayerScreenPrivate;
	if (const FClock* const Known = M_Clocks.Find(Timer))
	{
		// One that could not be made is not tried again.
		return Known->Widget.Get();
	}
	UW_MissionTimer* const Widget = CreateClock(World);
	M_Clocks.Add(Timer).Widget = Widget;
	if (not IsValid(Widget))
	{
		RTSFunctionLibrary::ReportError(TEXT("Custom mission: a trigger could not show its timer."));
		return nullptr;
	}
	Widget->SetVisibility(ESlateVisibility::HitTestInvisible);
	Widget->AddToViewport(ClockZOrder);
	FadeClocks();
	return Widget;
}

FString FWorldBuilderPlayerScreen::GetClockOf(const int32 Timer) const
{
	const FClock* const Clock = M_Clocks.Find(Timer);
	return Clock && Clock->Widget.IsValid() ? Clock->Text : FString();
}

void FWorldBuilderPlayerScreen::SetHasFilm(const bool bHasFilm)
{
	if (bM_HasFilm != bHasFilm)
	{
		bM_HasFilm = bHasFilm;
		FadeClocks();
	}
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
	URTSDynamicMusicSubsystem* const Battle = URTSDynamicMusicSubsystem::Get(&World);
	const bool bIsAboutToStart = IsValid(Battle) && Battle->GetIsEnabled() && not Manager->GetIsDynamicMusicEnabled();
	if (bIsAboutToStart && M_MusicBeforeBattle.IsSet())
	{
		// It takes a moment to start and would then play over this.
		Battle->StopDynamicMusic();
		bM_IsBattleMusicWaiting = true;
	}
	constexpr bool bFades = true;
	Manager->PlayNewMusicTracks(Type, bFades);
}

bool FWorldBuilderPlayerScreen::GetMusicFollowsBattle(const UWorld& World) const
{
	const URTSDynamicMusicSubsystem* const Battle = URTSDynamicMusicSubsystem::Get(&World);
	return bM_IsBattleMusicWaiting || (IsValid(Battle) && Battle->GetIsEnabled());
}

void FWorldBuilderPlayerScreen::QuietFilmMusic(const UWorld& World, const bool bIsQuiet)
{
	if (not bIsQuiet)
	{
		if (UAudioComponent* const Previous = M_QuietMusic.Get())
		{
			Previous->SetVolumeMultiplier(M_VolumeBeforeFilm);
		}
		M_QuietMusic.Reset();
		return;
	}
	UAudioComponent* const Music = WorldBuilderPlayerScreenPrivate::GetMusicComponent(World);
	if (not IsValid(Music) || Music->GetWorld() != &World || Music == M_QuietMusic.Get())
	{
		return;
	}
	constexpr float Silent = 0.f;
	M_QuietMusic = Music;
	M_VolumeBeforeFilm = Music->VolumeMultiplier;
	Music->SetVolumeMultiplier(Silent);
}

void FWorldBuilderPlayerScreen::ForgetEndedMusic(const URTSMusicManager* const Manager)
{
	if (Manager && Manager->GetIsDynamicMusicEnabled() && not Manager->GetIsScriptedMusicActive())
	{
		M_MusicBefore.Reset();
	}
}

void FWorldBuilderPlayerScreen::SetMusicFollowsBattle(const UWorld& World, const bool bFollows)
{
	URTSDynamicMusicSubsystem* const Battle = URTSDynamicMusicSubsystem::Get(&World);
	if (not IsValid(Battle) || GetMusicFollowsBattle(World) == bFollows)
	{
		return;
	}
	URTSMusicManager* const Manager = WorldBuilderPlayerScreenPrivate::GetMusicManager(World);
	ForgetEndedMusic(Manager);
	if (not bFollows)
	{
		EndBattleMusic(World, Manager);
		return;
	}
	const ERTSMusicType Now = Manager ? Manager->GetCurrentMusicType() : ERTSMusicType::None;
	M_MusicBeforeBattle = M_MusicBefore.Get(Now);
	bM_IsBattleMusicWaiting = M_MusicBefore.IsSet();
	if (not bM_IsBattleMusicWaiting)
	{
		Battle->StartDynamicMusic(FRTSDynamicMusicProfile());
	}
}

void FWorldBuilderPlayerScreen::EndBattleMusic(const UWorld& World, URTSMusicManager* const Manager)
{
	// What the map had before; combat music would otherwise play on for good.
	ERTSMusicType Before = M_MusicBeforeBattle.Get(ERTSMusicType::None);
	if (Before == ERTSMusicType::None)
	{
		Before = WorldBuilderPlayerScreenPrivate::GetGameMusic(EWorldBuilderMusic::Calm);
	}
	M_MusicBeforeBattle.Reset();
	bM_IsBattleMusicWaiting = false;
	if (URTSDynamicMusicSubsystem* const Battle = URTSDynamicMusicSubsystem::Get(&World))
	{
		Battle->StopDynamicMusic();
	}
	if (M_MusicBefore.IsSet())
	{
		// The music of a trigger plays on, and this comes after it.
		M_MusicBefore = Before;
		return;
	}
	if (Manager && Manager->GetHasTracksForType(Before))
	{
		constexpr bool bFades = true;
		Manager->PlayNewMusicTracks(Before, bFades);
	}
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
	URTSDynamicMusicSubsystem* const Battle = URTSDynamicMusicSubsystem::Get(&World);
	if (bM_IsBattleMusicWaiting && IsValid(Battle))
	{
		Battle->StartDynamicMusic(FRTSDynamicMusicProfile());
	}
	bM_IsBattleMusicWaiting = false;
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

void FWorldBuilderPlayerScreen::HoldView(const UWorld& World, const float Seconds)
{
	using namespace WorldBuilderPlayerScreenPrivate;
	const bool bIsTooSoon = M_LastHoldSeconds > 0.0 && World.GetTimeSeconds() - M_LastHoldSeconds < SecondsBetweenHolds;
	ACPPController* const Controller = FRTS_Statics::GetRTSController(&World);
	const bool bIsAllowed = bM_MayHoldView && not bM_IsHoldingView && not bIsTooSoon;
	if (not bIsAllowed || not IsValid(Controller) || not Controller->GetCanStartScreenTakeover())
	{
		return;
	}
	constexpr bool bHolds = true;
	if (not Controller->OnCinematicTakeOver(bHolds))
	{
		return;
	}
	bM_IsHoldingView = true;
	FadeClocks();
	AllowShakes(World);
	constexpr bool bLoops = false;
	constexpr float Shortest = 0.5f;
	World.GetTimerManager().SetTimer(M_HoldTimerHandle, FTimerDelegate::CreateWeakLambda(Controller, [this, Controller]
	{
		if (const UWorld* const MyWorld = Controller->GetWorld())
		{
			ReleaseView(*MyWorld);
		}
	}), FMath::Clamp(Seconds, Shortest, static_cast<float>(WorldBuilderTriggerLimits::MaxHoldSeconds)), bLoops);
}

void FWorldBuilderPlayerScreen::ReleaseView(const UWorld& World)
{
	if (not bM_IsHoldingView)
	{
		return;
	}
	bM_IsHoldingView = false;
	M_LastHoldSeconds = World.GetTimeSeconds();
	World.GetTimerManager().ClearTimer(M_HoldTimerHandle);
	FadeClocks();
	ACPPController* const Controller = FRTS_Statics::GetRTSController(&World);
	// The end screen locks the match and keeps the interface hidden with the same switch.
	if (IsValid(Controller) && not World.IsPaused() && not Controller->GetIsGameLocked())
	{
		constexpr bool bHolds = true;
		(void)Controller->OnCinematicTakeOver(not bHolds);
	}
}

void FWorldBuilderPlayerScreen::EndHolds(const UWorld& World)
{
	bM_MayHoldView = false;
	ReleaseView(World);
}

void FWorldBuilderPlayerScreen::Shake(const UWorld& World)
{
	// The project settings turn the shake of explosions off, but not that of guns.
	constexpr int32 HeavyGunMm = 380;
	URTSCameraShakeSubsystem* const Shakes = World.GetSubsystem<URTSCameraShakeSubsystem>();
	const ACPPController* const Controller = FRTS_Statics::GetRTSController(&World);
	if (not IsValid(Shakes) || not IsValid(Controller) || not IsValid(Controller->PlayerCameraManager))
	{
		return;
	}
	M_LastShakeSeconds = World.GetTimeSeconds();
	FRTSCameraShakeRequest Request;
	Request.M_WorldLocation = Controller->PlayerCameraManager->GetCameraLocation();
	Request.M_CalibreMm = HeavyGunMm;
	Request.M_EventType = ERTSCameraShakeEventType::WeaponFire;
	Shakes->RequestWeaponFireShake(Request);
}

void FWorldBuilderPlayerScreen::ShakeDuringFilm(const UWorld& World, const float Seconds)
{
	const URTSCameraShakeDeveloperSettings* const Settings = GetDefault<URTSCameraShakeDeveloperSettings>();
	const URTSGameUserSettings* const User = URTSGameUserSettings::Get();
	const ACPPController* const Controller = FRTS_Statics::GetRTSController(&World);
	if (not Settings->bM_EnableWeaponFireShake || not User || not User->GetCameraShakeEnabled()
		|| not IsValid(Controller) || not IsValid(Controller->PlayerCameraManager))
	{
		return;
	}
	const TSoftClassPtr<UCameraShakeBase>& ConfiguredClass =
		Settings->M_HeavyShakeClass.IsNull() ? Settings->M_NormalShakeClass : Settings->M_HeavyShakeClass;
	const TSubclassOf<UCameraShakeBase> ShakeClass = ConfiguredClass.LoadSynchronous();
	if (not ShakeClass)
	{
		return;
	}
	StopFilmShake(World);
	const float Strength = Settings->M_GlobalIntensityMultiplier * FMath::Clamp(User->GetCameraShakeMultiplier(),
		RTSGameUserSettingsRanges::MinCameraShakeMultiplier, RTSGameUserSettingsRanges::MaxCameraShakeMultiplier);
	FAddCameraShakeParams Shake(Strength);
	Shake.DurationOverride = Seconds;
	M_FilmShake = Controller->PlayerCameraManager->StartCameraShake(ShakeClass, Shake);
}

void FWorldBuilderPlayerScreen::StopFilmShake(const UWorld& World)
{
	UCameraShakeBase* const ShakeToStop = M_FilmShake.Get();
	M_FilmShake.Reset();
	if (not IsValid(ShakeToStop))
	{
		return;
	}
	const ACPPController* const Controller = FRTS_Statics::GetRTSController(&World);
	if (IsValid(Controller) && IsValid(Controller->PlayerCameraManager))
	{
		constexpr bool bImmediately = true;
		Controller->PlayerCameraManager->StopCameraShake(ShakeToStop, bImmediately);
	}
}

void FWorldBuilderPlayerScreen::AllowShakes(const UWorld& World)
{
	constexpr double SameMomentSeconds = 0.5;
	constexpr bool bBlocksShakes = true;
	if (URTSCameraShakeSubsystem* const Shakes = World.GetSubsystem<URTSCameraShakeSubsystem>())
	{
		Shakes->SetCinematicTakeOverActive(not bBlocksShakes);
	}
	if (M_LastShakeSeconds >= 0.0 && World.GetTimeSeconds() - M_LastShakeSeconds < SameMomentSeconds)
	{
		Shake(World);
	}
}

void FWorldBuilderPlayerScreen::Stop(const UWorld& World)
{
	QuietFilmMusic(World, false);
	StopFilmShake(World);
	HideCountdown();
	ShowTimers(World, {});
	World.GetTimerManager().ClearTimer(M_HoldTimerHandle);
	bM_IsHoldingView = false;
}
