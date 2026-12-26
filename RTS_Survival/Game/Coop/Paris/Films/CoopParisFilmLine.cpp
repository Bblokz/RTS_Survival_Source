// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CoopParisFilmLine.h"

#include "RTS_Survival/Game/Coop/Paris/CoopParisEngine.h"

#include "RTS_Survival/Game/Coop/Missions/View/CoopMissionView.h"
#include "RTS_Survival/Game/Coop/Paris/Speech/CoopParisCues.h"
#include "RTS_Survival/Game/Coop/Players/Films/CoopFilmCatalogue.h"
#include "RTS_Survival/GameUI/Portrait/PortraitSubtitle/SubtitleTextTiming.h"
#include "RTS_Survival/GameUI/Portrait/PortraitWidget/W_Portrait.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PortraitManager/PortraitManager.h"

namespace CoopParisFilmLinePrivate
{
	constexpr float MsPerSecond = static_cast<float>(CoopParis::MsPerSecond);
}

TOptional<FCoopParisFilmMoment> FCoopParisFilmLine::Find(const FCoopFilmCut& Cut, const ECoopParisFilm Film,
                                                         const int64 Offset)
{
	int64 Local = 0;
	const int32 Index = Cut.Segment(Offset, Local);
	const uint16 Cue = CoopParisCues::FindFilmCue(Film, Index);
	if (not Cut.Shots.IsValidIndex(Index) || Cue == 0)
	{
		return {};
	}
	const FCoopFilmShot& Row = Cut.Shots[Index];
	const float Delay = Row.Shot.VoiceLineDelaySeconds;
	FCoopParisFilmMoment Moment;
	Moment.Cue = Cue;
	Moment.Spoken = Local / CoopParisFilmLinePrivate::MsPerSecond - Delay;
	Moment.Available = Row.DurationMs / CoopParisFilmLinePrivate::MsPerSecond - Delay;
	const bool bIsUnrecorded = Row.Part == ECoopFilmPart::Tour && Row.Shot.VoiceLine == nullptr;
	return bIsUnrecorded && Moment.Spoken >= 0.f ? Moment : TOptional<FCoopParisFilmMoment>();
}

TArray<FCinematicTranscriptSentence> FCoopParisFilmLine::Fit(const FString& Text, const float AvailableSeconds)
{
	TArray<FCinematicTranscriptSentence> Sentences = SubtitleTextTiming::MakeSentences(Text);
	const float Seconds = SubtitleTextTiming::GetSeconds(Sentences);
	if (Seconds <= AvailableSeconds || AvailableSeconds <= 0.f)
	{
		return Sentences;
	}
	const float Scale = AvailableSeconds / Seconds;
	for (FCinematicTranscriptSentence& Sentence : Sentences)
	{
		for (FCinematicTranscriptWord& Word : Sentence.Words)
		{
			Word.StartSeconds *= Scale;
			Word.EndSeconds *= Scale;
		}
	}
	return Sentences;
}

void FCoopParisFilmLine::Start(ACPPController& Viewer, const UCoopCueCatalogue* const Catalogue)
{
	M_Viewer = &Viewer;
	M_Catalogue = Catalogue;
}

void FCoopParisFilmLine::Show(const TOptional<FCoopParisFilmMoment>& Moment)
{
	if (not Moment.IsSet())
	{
		Hide();
		return;
	}
	if (Moment->Cue != M_Cue || not M_Portrait.IsValid())
	{
		Hide();
		Open(Moment.GetValue());
	}
	if (M_Seconds.IsValid())
	{
		*M_Seconds = Moment->Spoken;
	}
}

void FCoopParisFilmLine::Open(const FCoopParisFilmMoment& Moment)
{
	const FCoopCueDefinition* const Entry = M_Catalogue.IsValid() ? M_Catalogue->Entries.Find(Moment.Cue) : nullptr;
	UPlayerPortraitManager* const Portraits = M_Viewer.IsValid() ? M_Viewer->GetPlayerPortraitManager() : nullptr;
	if (Entry == nullptr || Entry->Subtitle.IsEmpty() || not IsValid(Portraits)
		|| not IsValid(Portraits->GetHudPortraitWidget()))
	{
		return;
	}
	// The manager would hide this portrait when an older line of its own ends.
	Portraits->StopCurrentPortraitPlayback();
	UW_Portrait* const Portrait = Portraits->GetActivePortraitWidget();
	if (not IsValid(Portrait))
	{
		return;
	}
	M_Cue = Moment.Cue;
	M_Portrait = Portrait;
	M_Seconds = MakeShared<float>(Moment.Spoken);
	const ERTSPortraitTypes Speaker = CoopParisCues::GetPortrait(*Entry);
	Portrait->UpdatePortrait(Speaker);
	Portrait->StartTextSubtitles(Speaker, Fit(Entry->Subtitle.ToString(), Moment.Available),
	                             [Seconds = M_Seconds]() { return *Seconds; });
}

void FCoopParisFilmLine::Hide()
{
	if (M_Cue == 0)
	{
		return;
	}
	M_Cue = 0;
	M_Seconds.Reset();
	const UPlayerPortraitManager* const Portraits = M_Viewer.IsValid() ? M_Viewer->GetPlayerPortraitManager() : nullptr;
	// A line of the manager may have taken the portrait over in the meantime.
	if (M_Portrait.IsValid() && IsValid(Portraits) && not Portraits->GetIsPortraitPlaying())
	{
		M_Portrait->HidePortrait();
	}
	M_Portrait.Reset();
}
