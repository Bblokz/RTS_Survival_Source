// Copyright (C) Bas Blokzijl - All rights reserved.

#include "VelbertCueQueue.h"

#include "RTS_Survival/Missions/Velbert/VelbertEngine.h"

#include "RTS_Survival/Missions/Velbert/Data/VelbertData.h"

namespace VelbertCueQueuePrivate
{
	constexpr int32 CutsIn = 1;
	constexpr int32 OnlyInSilence = 4;
	// News that is older than this is no news.
	constexpr double LatestSeconds = 10.0;
	// The same for urgent lines and answers, which wait for a line that is spoken.
	constexpr double LatestUrgentSeconds = 25.0;
}

bool FVelbertCueQueue::FWaiting::GetMayWaitLonger() const
{
	return Priority == VelbertCueQueuePrivate::CutsIn || bIsFollowUp;
}

bool FVelbertCueQueue::GetMaySay(const FVelbertCue& Cue, const FName Group, const double Now) const
{
	const double* const SaidAt = M_SaidAt.Find(Group);
	return SaidAt == nullptr || (not Cue.bOncePerMatch && Now - *SaidAt >= Cue.RepeatSeconds);
}

int32 FVelbertCueQueue::PickVariant(const FVelbertCue& Cue, const FName Group, const int32 Number)
{
	if (Cue.VariantRule == EVelbertVariantRule::ByNumber && Number >= 0)
	{
		return FMath::Min(Number, Cue.Variants.Num() - 1);
	}
	if (Cue.VariantRule == EVelbertVariantRule::Random)
	{
		return M_Random.RandRange(0, Cue.Variants.Num() - 1);
	}
	return M_Turns.FindOrAdd(Group)++ % Cue.Variants.Num();
}

void FVelbertCueQueue::Insert(const FVelbertCue& Cue, const FVelbertCuePick& Pick, const double Now, const bool bIsFollowUp)
{
	const FName Group = Pick.Group;
	FWaiting Line;
	Line.Pick = Pick;
	Line.Priority = Cue.Priority;
	Line.At = Now;
	Line.bIsFollowUp = bIsFollowUp;
	if (const double* const SaidAt = M_SaidAt.Find(Group))
	{
		Line.SaidBefore = *SaidAt;
	}
	M_SaidAt.Add(Group, Now);
	const int32 Place = M_Waiting.IndexOfByPredicate([&Line](const FWaiting& Other)
	{
		return Other.Priority > Line.Priority || (Line.bIsFollowUp && Other.Priority == Line.Priority);
	});
	M_Waiting.Insert(Line, Place == INDEX_NONE ? M_Waiting.Num() : Place);
}

EVelbertCueAnswer FVelbertCueQueue::Add(const FCues& Cues, const FName Group, const double Now,
                                      const EVelbertSpeaker Speaker, const int32 Number)
{
	const FVelbertCue* const Cue = Cues.Find(Group);
	if (Cue == nullptr || Cue->Variants.IsEmpty())
	{
		return EVelbertCueAnswer::NoRow;
	}
	if (not GetMaySay(*Cue, Group, Now))
	{
		return EVelbertCueAnswer::AlreadySaid;
	}
	const bool bIsSilent = Speaker == EVelbertSpeaker::Nobody && M_Waiting.IsEmpty();
	if (Cue->Priority >= VelbertCueQueuePrivate::OnlyInSilence && not bIsSilent)
	{
		return EVelbertCueAnswer::LeftOut;
	}
	constexpr bool bIsFollowUp = false;
	Insert(*Cue, {Group, PickVariant(*Cue, Group, Number)}, Now, bIsFollowUp);
	return EVelbertCueAnswer::Queued;
}

EVelbertCueAnswer FVelbertCueQueue::AddFollowUp(const FCues& Cues, const FName Group, const double Now)
{
	const FVelbertCue* const Cue = Cues.Find(Group);
	if (Cue == nullptr || Cue->Variants.IsEmpty())
	{
		return EVelbertCueAnswer::NoRow;
	}
	if (not GetMaySay(*Cue, Group, Now))
	{
		return EVelbertCueAnswer::AlreadySaid;
	}
	constexpr bool bIsFollowUp = true;
	Insert(*Cue, {Group, PickVariant(*Cue, Group, INDEX_NONE)}, Now, bIsFollowUp);
	return EVelbertCueAnswer::Queued;
}

void FVelbertCueQueue::Drop(const int32 Index)
{
	const FWaiting Line = M_Waiting[Index];
	M_Waiting.RemoveAt(Index);
	if (Line.SaidBefore.IsSet())
	{
		M_SaidAt.Add(Line.Pick.Group, Line.SaidBefore.GetValue());
		return;
	}
	M_SaidAt.Remove(Line.Pick.Group);
}

void FVelbertCueQueue::Clear()
{
	DropUnless([](FName) { return false; });
}

void FVelbertCueQueue::DropUnless(const TFunctionRef<bool(FName)> GetIsStillTrue)
{
	for (int32 Index = M_Waiting.Num() - 1; Index >= 0; --Index)
	{
		if (not GetIsStillTrue(M_Waiting[Index].Pick.Group))
		{
			Drop(Index);
		}
	}
}

void FVelbertCueQueue::DropLate(const double Now)
{
	using namespace VelbertCueQueuePrivate;
	for (int32 Index = M_Waiting.Num() - 1; Index >= 0; --Index)
	{
		const FWaiting& Line = M_Waiting[Index];
		if (Now - Line.At > (Line.GetMayWaitLonger() ? LatestUrgentSeconds : LatestSeconds))
		{
			Drop(Index);
		}
	}
}

void FVelbertCueQueue::HoldAge(const double Now)
{
	for (FWaiting& Line : M_Waiting)
	{
		if (Line.GetMayWaitLonger())
		{
			Line.At += Now - FMath::Clamp(M_LastTake, Line.At, Now);
		}
	}
}

TOptional<FVelbertCuePick> FVelbertCueQueue::Take(const double Now, const EVelbertSpeaker Speaker, const bool bIsHeld)
{
	using namespace VelbertCueQueuePrivate;
	if (bIsHeld)
	{
		HoldAge(Now);
	}
	M_LastTake = Now;
	DropLate(Now);
	if (bIsHeld || M_Waiting.IsEmpty() || Speaker == EVelbertSpeaker::Other)
	{
		return {};
	}
	// Two urgent lines follow each other; cutting one off would lose half of both.
	const bool bCutsOff = M_Waiting[0].Priority == CutsIn && M_PlayingPriority != CutsIn;
	if (Speaker == EVelbertSpeaker::Mission && not bCutsOff)
	{
		return {};
	}
	const FWaiting Next = M_Waiting[0];
	M_Waiting.RemoveAt(0);
	M_PlayingPriority = Next.Priority;
	return Next.Pick;
}
