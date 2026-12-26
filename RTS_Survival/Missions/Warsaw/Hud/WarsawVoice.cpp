// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WarsawVoice.h"

#include "RTS_Survival/Missions/Warsaw/WarsawEngine.h"

#include "Engine/DataTable.h"
#include "Misc/PackageName.h"
#include "RTS_Survival/Game/Coop/Berlin/Films/CoopBerlinSpeech.h"
#include "RTS_Survival/GameUI/Portrait/PortraitSubtitle/SubtitleTextTiming.h"
#include "RTS_Survival/GameUI/Portrait/PortraitWidget/W_Portrait.h"
#include "RTS_Survival/Missions/Warsaw/Data/WarsawData.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PortraitManager/PortraitManager.h"
#include "Sound/SoundBase.h"
#include "UObject/UnrealType.h"

namespace WarsawVoicePrivate
{
	// The game's own transcripts and those of this mission together; written by the cinema scripts.
	const TCHAR* const TablePackage = TEXT("/Game/RTS_Survival/Maps/GerMissions/Ger_Warschau/CDT_WarsawTranscripts");
	const TCHAR* const TablePath =
		TEXT("/Game/RTS_Survival/Maps/GerMissions/Ger_Warschau/CDT_WarsawTranscripts.CDT_WarsawTranscripts");

	/** The property is protected and meant for the Blueprint, so it is set by name on the one widget. */
	bool TrySetTable(UW_Portrait& Portrait)
	{
		const FSoftObjectProperty* const Table =
			FindFProperty<FSoftObjectProperty>(UW_Portrait::StaticClass(), TEXT("TranscriptTable"));
		if (Table == nullptr)
		{
			return false;
		}
		Table->SetPropertyValue_InContainer(&Portrait, FSoftObjectPtr(FSoftObjectPath(TablePath)));
		return true;
	}
}

void FWarsawVoice::Start(ACPPController& Viewer)
{
	M_Viewer = &Viewer;
}

UPlayerPortraitManager* FWarsawVoice::GetPortraits() const
{
	UPlayerPortraitManager* const Portraits = M_Viewer.IsValid() ? M_Viewer->GetPlayerPortraitManager() : nullptr;
	return IsValid(Portraits) && IsValid(Portraits->GetHudPortraitWidget()) ? Portraits : nullptr;
}

void FWarsawVoice::UseTranscriptsOfMap()
{
	using namespace WarsawVoicePrivate;
	const UPlayerPortraitManager* const Portraits = GetPortraits();
	UW_Portrait* const Portrait = Portraits ? Portraits->GetActivePortraitWidget() : nullptr;
	if (not IsValid(Portrait) || M_Prepared == Portrait)
	{
		return;
	}
	M_Prepared = Portrait;
	const bool bIsSet = FPackageName::DoesPackageExist(TablePackage) && TrySetTable(*Portrait);
	UE_LOG(LogWarsaw, Display, TEXT("RTS_WARSAW transcripts widget=%s set=%d"), *Portrait->GetName(), bIsSet ? 1 : 0);
}

bool FWarsawVoice::GetIsOwnLineOn() const
{
	const UPlayerPortraitManager* const Portraits = GetPortraits();
	return bM_HasStartedLine && Portraits && Portraits->GetIsPortraitPlaying()
		&& Portraits->GetWorld()->GetTimeSeconds() < M_EndsAt;
}

EWarsawSpeaker FWarsawVoice::GetSpeaker() const
{
	const UPlayerPortraitManager* const Portraits = GetPortraits();
	if (Portraits == nullptr)
	{
		return EWarsawSpeaker::Nobody;
	}
	if (GetIsOwnLineOn())
	{
		return EWarsawSpeaker::Mission;
	}
	const UAudioComponent* const Announcer = CoopBerlinSpeech::FindVoice(*M_Viewer);
	const bool bIsAnnouncerOn = IsValid(Announcer) && Announcer->IsPlaying();
	return Portraits->GetIsPortraitPlaying() || bIsAnnouncerOn ? EWarsawSpeaker::Other : EWarsawSpeaker::Nobody;
}

bool FWarsawVoice::Play(const FWarsawCueLine& Line)
{
	UPlayerPortraitManager* const Portraits = GetPortraits();
	USoundBase* const Voice = Line.Voice.IsNull() ? nullptr : Line.Voice.LoadSynchronous();
	if (Portraits == nullptr || (not IsValid(Voice) && Line.Text.IsEmptyOrWhitespace()))
	{
		return false;
	}
	if (GetIsOwnLineOn())
	{
		// A text line has no sound; the manager then stops the request without one.
		Portraits->StopPortraitLines({TObjectPtr<USoundBase>(M_Voice.Get())});
	}
	const ERTSPortraitTypes Portrait =
		Line.Portrait == ERTSPortraitTypes::None ? ERTSPortraitTypes::GermanAnnouncer : Line.Portrait;
	M_Voice = Voice;
	bM_HasStartedLine = true;
	if (IsValid(Voice))
	{
		M_EndsAt = Portraits->GetWorld()->GetTimeSeconds() + Voice->GetDuration();
		Portraits->PlayPortrait(Portrait, Voice);
		return true;
	}
	const FString Text = Line.Text.ToString();
	M_EndsAt = Portraits->GetWorld()->GetTimeSeconds()
		+ SubtitleTextTiming::GetSeconds(SubtitleTextTiming::MakeSentences(Text));
	Portraits->PlayTextMessage(Portrait, Text);
	return true;
}

void FWarsawVoice::StopOwnVoice()
{
	if (GetIsOwnLineOn() && M_Voice.IsValid())
	{
		GetPortraits()->StopPortraitLines({TObjectPtr<USoundBase>(M_Voice.Get())});
		bM_HasStartedLine = false;
	}
}
