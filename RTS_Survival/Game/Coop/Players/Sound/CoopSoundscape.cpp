// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CoopSoundscape.h"

#include "Engine/World.h"
#include "RTS_Survival/Audio/Ambience/RTSAmbienceSubsystem.h"
#include "RTS_Survival/Game/RTSGameInstance/RTSGameInstance.h"
#include "RTS_Survival/Music/DynamicMusic/RTSDynamicMusicSettings.h"
#include "RTS_Survival/Music/DynamicMusic/RTSDynamicMusicSubsystem.h"
#include "RTS_Survival/Music/RTSMusicManager/RTSMusicManager.h"

FRTSDynamicMusicProfile FCoopSoundscape::MakeBattleProfile()
{
	// Both calm playlists are empty on the placed Berlin manager.
	FRTSDynamicMusicProfile Profile;
	Profile.CombatMusicTypes.Add(ERTSMusicType::TensionOrchestra);
	Profile.IntenseCombatMusicTypes.Add(ERTSMusicType::CombatOrchestra);
	return Profile;
}

void FCoopSoundscape::Start(const UWorld& World)
{
	if (bM_IsActive)
	{
		return;
	}
	bM_IsActive = true;
	URTSAmbienceSubsystem* const Ambience = URTSAmbienceSubsystem::Get(&World);
	if (IsValid(Ambience) && Ambience->GetCurrentAmbienceType() == ERTSAmbienceType::None)
	{
		Ambience->StartAmbience(ERTSAmbienceType::RuinedCity);
	}
	// Guest health changes and replayed vehicle fire already report combat through URTSComponent.
	URTSDynamicMusicSubsystem* const Music = URTSDynamicMusicSubsystem::Get(&World);
	if (IsValid(Music) && not Music->GetIsEnabled())
	{
		Music->StartDynamicMusic(MakeBattleProfile());
	}
	UE_LOG(LogTemp, Display, TEXT("RTS_COOP_SOUND start ambience=%s music=%d"),
	       IsValid(Ambience) ? *UEnum::GetValueAsString(Ambience->GetCurrentAmbienceType()) : TEXT("none"),
	       IsValid(Music) && Music->GetIsEnabled());
}

void FCoopSoundscape::Stop(const UWorld& World)
{
	if (not bM_IsActive)
	{
		return;
	}
	bM_IsActive = false;
	UE_LOG(LogTemp, Display, TEXT("RTS_COOP_SOUND stop"));
	URTSAmbienceSubsystem* const Ambience = URTSAmbienceSubsystem::Get(&World);
	if (IsValid(Ambience) && Ambience->GetCurrentAmbienceType() == ERTSAmbienceType::RuinedCity)
	{
		Ambience->StopAmbience();
	}
	URTSDynamicMusicSubsystem* const Music = URTSDynamicMusicSubsystem::Get(&World);
	if (not IsValid(Music) || not Music->GetIsEnabled())
	{
		return;
	}
	// StopDynamicMusic detaches the manager but leaves its current track playing.
	const URTSGameInstance* const Instance = World.GetGameInstance<URTSGameInstance>();
	URTSMusicManager* const Manager = IsValid(Instance) ? Instance->GetMusicManager() : nullptr;
	if (IsValid(Manager) && Manager->GetIsDynamicMusicEnabled())
	{
		Manager->FadeOutDynamicMusic(GetDefault<URTSDynamicMusicSettings>()->CalmFadeOutSeconds);
	}
	Music->StopDynamicMusic();
}
