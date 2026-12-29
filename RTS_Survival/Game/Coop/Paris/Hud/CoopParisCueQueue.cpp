// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CoopParisCueQueue.h"

#include "RTS_Survival/Game/Coop/Paris/CoopParisEngine.h"

#include "RTS_Survival/Game/Coop/Paris/Speech/CoopParisCues.h"

namespace CoopParisCueQueuePrivate
{
	bool GetIsPatient(const uint16 Cue)
	{
		const FCoopParisLineGroup* const Group = CoopParisCues::FindGroup(Cue);
		return Group != nullptr && Group->bIsPatient;
	}

	int64 GetLatestMs(const bool bIsPatient)
	{
		return bIsPatient ? FCoopParisCueQueue::PatientLatestMs : FCoopParisCueQueue::LatestMs;
	}
}

void FCoopParisCueQueue::Receive(const TArray<FCoopParisCueRow>& Rows, const int64 Now, const uint8 LocalPlayer,
                                 const bool bIsSpeaking)
{
	for (const FCoopParisCueRow& Row : Rows)
	{
		// The difference stays right when the counter starts again at zero.
		const bool bIsSeen = M_LastSerial.IsSet() && static_cast<int16>(Row.Serial - M_LastSerial.GetValue()) <= 0;
		if (bIsSeen)
		{
			continue;
		}
		M_LastSerial = Row.Serial;
		const bool bIsForMe = (Row.Audience & CoopParis::PlayerBit(LocalPlayer)) != 0;
		if (bIsForMe && Now - Row.At <= CoopParisCueQueuePrivate::GetLatestMs(CoopParisCueQueuePrivate::GetIsPatient(Row.Cue)))
		{
			Add(Row, bIsSpeaking);
		}
	}
}

void FCoopParisCueQueue::Add(const FCoopParisCueRow& Row, const bool bIsSpeaking)
{
	const uint8 Priority = CoopParisCues::GetPriority(Row.Cue);
	if (Priority >= CoopParisCues::OnlyWhenSilent && (bIsSpeaking || not M_Waiting.IsEmpty()))
	{
		return;
	}
	const bool bIsPatient = CoopParisCueQueuePrivate::GetIsPatient(Row.Cue);
	if (bIsPatient && M_PatientStartedAt.IsSet() && Row.At - M_PatientStartedAt.GetValue() < PatientPauseMs)
	{
		return;
	}
	if (bIsPatient)
	{
		// The reminder takes the place of the first one that still waits.
		Forget(Row.Cue);
	}
	const auto GetGoesBefore = [Priority, bIsPatient](const FWaiting& Other)
	{
		return Other.Priority > Priority || (bIsPatient && Other.Priority == Priority);
	};
	int32 Place = M_Waiting.Num();
	while (Place > 0 && GetGoesBefore(M_Waiting[Place - 1]))
	{
		--Place;
	}
	M_Waiting.Insert({Row.Cue, Priority, Row.At, bIsPatient}, Place);
}

void FCoopParisCueQueue::Forget(const uint16 Cue)
{
	M_Waiting.RemoveAll([Cue](const FWaiting& Line) { return Line.Cue == Cue; });
}

TOptional<uint16> FCoopParisCueQueue::Take(const int64 Now, const bool bIsSpeaking, const bool bIsFilmOnScreen)
{
	M_Waiting.RemoveAll([Now](const FWaiting& Line)
	{
		const int64 Latest = CoopParisCueQueuePrivate::GetLatestMs(Line.bIsPatient);
		const bool bIsLost = Line.Priority != CoopParisCues::Urgent && Now - Line.At > Latest;
		if (bIsLost)
		{
			UE_LOG(LogTemp, Display, TEXT("RTS_PARIS line_lost=%d, others spoke for too long"), Line.Cue);
		}
		return bIsLost;
	});
	if (not bIsSpeaking)
	{
		M_PlayingPriority = 0;
	}
	if (bIsFilmOnScreen || M_Waiting.IsEmpty())
	{
		return {};
	}
	// Two urgent lines follow each other; cutting one off would lose half of both.
	const FWaiting Next = M_Waiting[0];
	const bool bCutsOff = Next.Priority == CoopParisCues::Urgent && M_PlayingPriority != CoopParisCues::Urgent;
	if (bIsSpeaking && not bCutsOff)
	{
		return {};
	}
	M_Waiting.RemoveAt(0);
	M_PlayingPriority = Next.Priority;
	if (Next.bIsPatient)
	{
		M_PatientStartedAt = Now;
	}
	return Next.Cue;
}
