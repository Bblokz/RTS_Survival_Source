// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CoopParisVoice.h"

#include "RTS_Survival/Game/Coop/Paris/CoopParisEngine.h"

#include "RTS_Survival/Game/Coop/Berlin/Films/CoopBerlinSpeech.h"
#include "RTS_Survival/Game/Coop/Missions/View/CoopMissionView.h"
#include "RTS_Survival/Game/Coop/Paris/Speech/CoopParisCues.h"
#include "RTS_Survival/Player/PortraitManager/PortraitManager.h"
#include "Sound/SoundBase.h"

void FCoopParisVoice::Start(ACPPController& Viewer, const UCoopCueCatalogue* const Catalogue)
{
	M_Viewer = &Viewer;
	M_Catalogue = Catalogue;
}

bool FCoopParisVoice::GetIsSpeaking() const
{
	if (not M_Viewer.IsValid())
	{
		return false;
	}
	const UPlayerPortraitManager* const Portraits = M_Viewer->GetPlayerPortraitManager();
	if (IsValid(Portraits) && Portraits->GetIsPortraitPlaying())
	{
		return true;
	}
	const UAudioComponent* const Voice = CoopBerlinSpeech::FindVoice(*M_Viewer);
	return IsValid(Voice) && Voice->IsPlaying();
}

void FCoopParisVoice::Play(const uint16 Cue)
{
	const FCoopCueDefinition* const Entry = M_Catalogue.IsValid() ? M_Catalogue->Entries.Find(Cue) : nullptr;
	UPlayerPortraitManager* const Portraits = M_Viewer.IsValid() ? M_Viewer->GetPlayerPortraitManager() : nullptr;
	if (Entry == nullptr || not IsValid(Portraits))
	{
		return;
	}
	Stop();
	if (USoundBase* const Recording = CoopParisCues::FindRecording(*Entry); IsValid(Recording))
	{
		Portraits->PlayPortrait(CoopParisCues::GetPortrait(*Entry), Recording);
		bM_HasStartedLine = true;
		return;
	}
	if (not Entry->Subtitle.IsEmpty())
	{
		Portraits->PlayTextMessage(CoopParisCues::GetPortrait(*Entry), Entry->Subtitle.ToString());
		bM_HasStartedLine = true;
	}
}

void FCoopParisVoice::Stop()
{
	bM_HasStartedLine = false;
	if (not M_Viewer.IsValid() || not GetIsSpeaking())
	{
		return;
	}
	if (UPlayerPortraitManager* const Portraits = M_Viewer->GetPlayerPortraitManager(); IsValid(Portraits))
	{
		Portraits->StopCurrentPortraitPlayback();
	}
	UPlayerAudioController* const Audio = M_Viewer->GetPlayerAudioController();
	UAudioComponent* const Voice = CoopBerlinSpeech::FindVoice(*M_Viewer);
	if (IsValid(Audio) && IsValid(Voice) && Voice->IsPlaying())
	{
		Audio->StopCustomAnnouncerVoiceLine(Voice->GetSound());
	}
}

void FCoopParisVoice::StopOwn()
{
	if (bM_HasStartedLine)
	{
		Stop();
	}
}
