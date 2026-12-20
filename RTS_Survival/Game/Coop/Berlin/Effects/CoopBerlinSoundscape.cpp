#include "../Hud/CoopBerlinHud.h"

#include "Engine/World.h"
#include "RTS_Survival/Audio/Ambience/RTSAmbienceSubsystem.h"
#include "RTS_Survival/Game/RTSGameInstance/RTSGameInstance.h"
#include "RTS_Survival/Music/DynamicMusic/RTSDynamicMusicSettings.h"
#include "RTS_Survival/Music/DynamicMusic/RTSDynamicMusicSubsystem.h"
#include "RTS_Survival/Music/RTSMusicManager/RTSMusicManager.h"

FRTSDynamicMusicProfile CoopBerlinAudio::BattleProfile()
{
	// Both calm playlists are empty on the placed Berlin manager.
	FRTSDynamicMusicProfile Profile;
	Profile.CombatMusicTypes.Add(ERTSMusicType::TensionOrchestra);
	Profile.IntenseCombatMusicTypes.Add(ERTSMusicType::CombatOrchestra);
	return Profile;
}

void UCoopBerlinHud::StartSoundscape()
{
	if (bM_SoundscapeActive)
	{
		return;
	}
	bM_SoundscapeActive = true;
	auto* const Ambience = URTSAmbienceSubsystem::Get(this);
	if (IsValid(Ambience) && Ambience->GetCurrentAmbienceType() == ERTSAmbienceType::None)
	{
		Ambience->StartAmbience(ERTSAmbienceType::RuinedCity);
	}
	// Guest health changes and replayed vehicle fire already report combat through URTSComponent.
	auto* const Music = URTSDynamicMusicSubsystem::Get(this);
	if (IsValid(Music) && not Music->GetIsEnabled())
	{
		Music->StartDynamicMusic(CoopBerlinAudio::BattleProfile());
	}
}

void UCoopBerlinHud::StopSoundscape()
{
	if (not bM_SoundscapeActive)
	{
		return;
	}
	bM_SoundscapeActive = false;
	auto* const Ambience = URTSAmbienceSubsystem::Get(this);
	if (IsValid(Ambience) && Ambience->GetCurrentAmbienceType() == ERTSAmbienceType::RuinedCity)
	{
		Ambience->StopAmbience();
	}
	auto* const Music = URTSDynamicMusicSubsystem::Get(this);
	if (not IsValid(Music) || not Music->GetIsEnabled())
	{
		return;
	}
	// StopDynamicMusic detaches the manager but leaves its current track playing.
	const auto* const Instance = GetWorld()->GetGameInstance<URTSGameInstance>();
	auto* const Manager = IsValid(Instance) ? Instance->GetMusicManager() : nullptr;
	if (IsValid(Manager) && Manager->GetIsDynamicMusicEnabled())
	{
		Manager->FadeOutDynamicMusic(GetDefault<URTSDynamicMusicSettings>()->CalmFadeOutSeconds);
	}
	Music->StopDynamicMusic();
}
