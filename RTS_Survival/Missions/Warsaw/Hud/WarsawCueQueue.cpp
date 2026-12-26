// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WarsawCueQueue.h"

#include "RTS_Survival/Missions/Warsaw/WarsawEngine.h"

#include "RTS_Survival/Missions/Warsaw/Data/WarsawData.h"
#include "RTS_Survival/Missions/Warsaw/Hud/WarsawTalk.h"

namespace WarsawCueQueuePrivate
{
	constexpr int32 CutsIn = 1;
	constexpr int32 OnlyInSilence = 4;
	// News that is older than this is no news.
	constexpr double LatestSeconds = 10.0;
}

bool FWarsawCueQueue::GetMaySay(const FWarsawCue& Cue, const FName Group, const double Now) const
{
	const double* const SaidAt = M_SaidAt.Find(Group);
	return SaidAt == nullptr || (not Cue.bOncePerMatch && Now - *SaidAt >= Cue.RepeatSeconds);
}

int32 FWarsawCueQueue::PickVariant(const FWarsawCue& Cue, const FWarsawSaying& Saying)
{
	const int32 Last = Cue.Variants.Num() - 1;
	switch (Cue.VariantRule)
	{
	case EWarsawVariantRule::ByDeliveries: return FMath::Clamp(Saying.Number - 1, 0, Last);
	case EWarsawVariantRule::Random: return M_Random.RandRange(0, Last);
	default: return M_Turns.FindOrAdd(Saying.Group)++ % Cue.Variants.Num();
	}
}

void FWarsawCueQueue::Insert(const FWarsawCue& Cue, const FWarsawSaying& Saying, const double Now, const bool bIsFollowUp)
{
	FWaiting Line;
	Line.Pick.Group = Saying.Group;
	Line.Pick.Variant = PickVariant(Cue, Saying);
	Line.Priority = Cue.Priority;
	Line.At = Now;
	Line.bIsFollowUp = bIsFollowUp;
	if (const double* const SaidAt = M_SaidAt.Find(Saying.Group))
	{
		Line.SaidBefore = *SaidAt;
	}
	M_SaidAt.Add(Saying.Group, Now);
	const int32 Place = M_Waiting.IndexOfByPredicate([&Line](const FWaiting& Other)
	{
		return Other.Priority > Line.Priority || (Line.bIsFollowUp && Other.Priority == Line.Priority);
	});
	M_Waiting.Insert(Line, Place == INDEX_NONE ? M_Waiting.Num() : Place);
}

EWarsawCueAnswer FWarsawCueQueue::Add(const FCues& Cues, const FWarsawSaying& Saying, const double Now,
                                      const EWarsawSpeaker Speaker)
{
	const FWarsawCue* const Cue = Cues.Find(Saying.Group);
	if (Cue == nullptr || Cue->Variants.IsEmpty())
	{
		return EWarsawCueAnswer::NoRow;
	}
	if (not GetMaySay(*Cue, Saying.Group, Now))
	{
		return EWarsawCueAnswer::AlreadySaid;
	}
	const bool bIsSilent = Speaker == EWarsawSpeaker::Nobody && M_Waiting.IsEmpty();
	if (Cue->Priority >= WarsawCueQueuePrivate::OnlyInSilence && not bIsSilent)
	{
		return EWarsawCueAnswer::LeftOut;
	}
	constexpr bool bIsFollowUp = false;
	Insert(*Cue, Saying, Now, bIsFollowUp);
	return EWarsawCueAnswer::Queued;
}

EWarsawCueAnswer FWarsawCueQueue::AddFollowUp(const FCues& Cues, const FName Group, const double Now)
{
	const FWarsawCue* const Cue = Cues.Find(Group);
	if (Cue == nullptr || Cue->Variants.IsEmpty())
	{
		return EWarsawCueAnswer::NoRow;
	}
	if (not GetMaySay(*Cue, Group, Now))
	{
		return EWarsawCueAnswer::AlreadySaid;
	}
	constexpr bool bIsFollowUp = true;
	Insert(*Cue, {Group, 0}, Now, bIsFollowUp);
	return EWarsawCueAnswer::Queued;
}

void FWarsawCueQueue::DropLate(const double Now)
{
	using namespace WarsawCueQueuePrivate;
	for (int32 Index = M_Waiting.Num() - 1; Index >= 0; --Index)
	{
		const FWaiting& Line = M_Waiting[Index];
		if (Line.Priority == CutsIn || Line.bIsFollowUp || Now - Line.At <= LatestSeconds)
		{
			continue;
		}
		if (Line.SaidBefore.IsSet())
		{
			M_SaidAt.Add(Line.Pick.Group, Line.SaidBefore.GetValue());
		}
		else
		{
			M_SaidAt.Remove(Line.Pick.Group);
		}
		M_Waiting.RemoveAt(Index);
	}
}

TOptional<FWarsawCuePick> FWarsawCueQueue::Take(const double Now, const EWarsawSpeaker Speaker, const bool bIsHeld)
{
	using namespace WarsawCueQueuePrivate;
	DropLate(Now);
	if (bIsHeld || M_Waiting.IsEmpty() || Speaker == EWarsawSpeaker::Other)
	{
		return {};
	}
	// Two urgent lines follow each other; cutting one off would lose half of both.
	const bool bCutsOff = M_Waiting[0].Priority == CutsIn && M_PlayingPriority != CutsIn;
	if (Speaker == EWarsawSpeaker::Mission && not bCutsOff)
	{
		return {};
	}
	const FWaiting Next = M_Waiting[0];
	M_Waiting.RemoveAt(0);
	M_PlayingPriority = Next.Priority;
	return Next.Pick;
}

void FWarsawCueQueue::DropPocket(const EWarsawPocket Pocket)
{
	const FString Word = FWarsawTalk::ForPocket(TEXT("_"), Pocket).ToString();
	const FName AboutTheFall = FWarsawTalk::ForPocket(TEXT("Warsaw_Fallen_"), Pocket);
	M_Waiting.RemoveAll([&Word, AboutTheFall](const FWaiting& Line)
	{
		return Line.Pick.Group != AboutTheFall && Line.Pick.Group.ToString().EndsWith(Word);
	});
}
