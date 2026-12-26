// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CoopParisCueQueue.h"

#include "RTS_Survival/Game/Coop/Paris/CoopParisEngine.h"

#include "RTS_Survival/Game/Coop/Paris/Speech/CoopParisCues.h"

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
		if (bIsForMe && Now - Row.At <= LatestMs)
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
	int32 Place = M_Waiting.Num();
	while (Place > 0 && M_Waiting[Place - 1].Priority > Priority)
	{
		--Place;
	}
	M_Waiting.Insert({Row.Cue, Priority, Row.At}, Place);
}

TOptional<uint16> FCoopParisCueQueue::Take(const int64 Now, const bool bIsSpeaking, const bool bIsFilmOnScreen)
{
	M_Waiting.RemoveAll([Now](const FWaiting& Line)
	{
		return Line.Priority != CoopParisCues::Urgent && Now - Line.At > LatestMs;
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
	return Next.Cue;
}
