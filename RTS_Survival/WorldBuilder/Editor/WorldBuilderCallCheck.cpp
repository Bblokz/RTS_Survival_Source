// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderCallCheck.h"

#include "RTS_Survival/WorldBuilder/Document/WorldBuilderMission.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderTriggerIndex.h"
#include "WorldBuilderCallTimes.h"
#include "WorldBuilderTriggerEditor.h"

FWorldBuilderCallCheck::FWorldBuilderCallCheck(const FWorldBuilderMission& Mission, const FWorldBuilderTriggerIndex& Index)
	: M_Mission(Mission)
	, M_Index(Index)
{
	for (const FWorldBuilderTrigger& Trigger : Mission.Triggers)
	{
		const WorldBuilderCallTimes::FTimes Times = WorldBuilderCallTimes::Find(Trigger.Actions);
		M_BusySeconds.Add(Trigger.Id, FMath::Max<double>(Trigger.PauseSeconds, Times.Longest));
		for (const TPair<int32, double>& Call : Times.LastCalls)
		{
			if (Index.FindTrigger(Call.Key) != INDEX_NONE)
			{
				M_Followers.FindOrAdd(Trigger.Id).Add({Call.Key, Call.Value});
			}
		}
		for (const int32 Listener : Index.FindListeners(Trigger.Id))
		{
			// It happens when the other one begins, so that one's waits do not count.
			M_Followers.FindOrAdd(Trigger.Id).Add({Listener, 0.0});
		}
	}
	FindCircles();
}

void FWorldBuilderCallCheck::FindCircles()
{
	for (const FWorldBuilderTrigger& Trigger : M_Mission.Triggers)
	{
		if (Trigger.bIsEnabled && Trigger.MaxRuns == WorldBuilderTriggerLimits::NoMaxRuns)
		{
			M_InCircle.Add(Trigger.Id);
		}
	}
	TMap<int32, TArray<int32>> Leaders;
	// How many of the others in the set run each one, and how many it runs.
	TMap<int32, int32> Before;
	TMap<int32, int32> Behind;
	const auto ForEachFollower = [this](const int32 Id, const TFunctionRef<void(int32)> Visitor)
	{
		const TArray<FFollower>* const Following = M_Followers.Find(Id);
		for (int32 Index = 0; Following && Index < Following->Num(); ++Index)
		{
			Visitor((*Following)[Index].Id);
		}
	};
	for (const int32 Id : M_InCircle)
	{
		ForEachFollower(Id, [&](const int32 Follower)
		{
			Leaders.FindOrAdd(Follower).Add(Id);
			++Before.FindOrAdd(Follower);
			Behind.FindOrAdd(Id) += M_InCircle.Contains(Follower) ? 1 : 0;
		});
	}
	TArray<int32> Ends = M_InCircle.Array().FilterByPredicate([&](const int32 Id) { return Before.FindRef(Id) == 0 || Behind.FindRef(Id) == 0; });
	while (not Ends.IsEmpty())
	{
		const int32 Id = Ends.Pop();
		if (M_InCircle.Remove(Id) == 0)
		{
			continue;
		}
		ForEachFollower(Id, [&](const int32 Follower)
		{
			if (--Before.FindOrAdd(Follower) == 0)
			{
				Ends.Add(Follower);
			}
		});
		for (const int32 Leader : Leaders.FindRef(Id))
		{
			if (--Behind.FindOrAdd(Leader) == 0)
			{
				Ends.Add(Leader);
			}
		}
	}
}

bool FWorldBuilderCallCheck::GetIsOnWay(const TArray<FStep>& Steps, const int32 Way, const int32 Other, int32& WorkLeft)
{
	TSet<int32> Ids;
	for (int32 Each = Other; Each != INDEX_NONE; Each = Steps[Each].Before)
	{
		--WorkLeft;
		Ids.Add(Steps[Each].Id);
	}
	for (int32 Each = Steps[Way].Before; Each != INDEX_NONE; Each = Steps[Each].Before)
	{
		--WorkLeft;
		if (not Ids.Contains(Steps[Each].Id))
		{
			return false;
		}
	}
	return true;
}

bool FWorldBuilderCallCheck::GetIsNew(const TArray<FStep>& Steps, const FStep& Step, TMap<int32, TArray<int32>>& Seen, const bool bIsThorough,
                                      int32& WorkLeft)
{
	// More ways to one trigger than this only cost time.
	constexpr int32 MostWays = 16;
	const TArray<int32>* const Ways = Seen.Find(Step.Id);
	if (not Ways)
	{
		return true;
	}
	const bool bIsWorse = Ways->ContainsByPredicate([&](const int32 Way)
	{
		// A better way through another trigger can be closed later on, where it would come there a second time.
		return Steps[Way].Rest >= Step.Rest && Steps[Way].Busy <= Step.Busy
			&& (not bIsThorough || GetIsOnWay(Steps, Way, Step.Before, WorkLeft));
	});
	if (bIsWorse || Ways->Num() >= MostWays)
	{
		return false;
	}
	for (int32 Before = Step.Before; Before != INDEX_NONE; Before = Steps[Before].Before)
	{
		--WorkLeft;
		if (Steps[Before].Id == Step.Id || WorkLeft < 0)
		{
			// Another circle on the way; it is reported at its own triggers.
			return false;
		}
	}
	return true;
}

bool FWorldBuilderCallCheck::GetRunsItself(const FWorldBuilderTrigger& Trigger) const
{
	constexpr bool bIsThorough = true;
	return M_GoesOn.Contains(Trigger.Id)
		|| (M_InCircle.Contains(Trigger.Id) && (GetFindsWayBack(Trigger, not bIsThorough) || GetFindsWayBack(Trigger, bIsThorough)));
}

bool FWorldBuilderCallCheck::GetFindsWayBack(const FWorldBuilderTrigger& Trigger, const bool bIsThorough) const
{
	// Triggers that run each other in a great many ways only miss an advice.
	constexpr int32 MostWork = 100000;
	constexpr int32 MostWorkOfThorough = 20000;
	int32 WorkLeft = bIsThorough ? MostWorkOfThorough : MostWork;
	TArray<FStep> Steps = {{Trigger.Id, 0.0, 0.0, INDEX_NONE}};
	// The steps that lead to each trigger.
	TMap<int32, TArray<int32>> Seen;
	for (int32 Number = 0; Number < Steps.Num() && WorkLeft >= 0; ++Number)
	{
		const FStep Step = Steps[Number];
		const TArray<FFollower>* const Following = M_Followers.Find(Step.Id);
		if (not Following)
		{
			continue;
		}
		const double Busy = FMath::Max(Step.Busy, M_BusySeconds.FindRef(Step.Id));
		for (const FFollower& Follower : *Following)
		{
			if (not M_InCircle.Contains(Follower.Id))
			{
				continue;
			}
			const FStep After = {Follower.Id, Step.Rest + Follower.Rest, Busy, Number};
			if (Follower.Id == Trigger.Id && After.Rest >= Busy)
			{
				for (int32 Before = Number; Before != INDEX_NONE; Before = Steps[Before].Before)
				{
					M_GoesOn.Add(Steps[Before].Id);
				}
				return true;
			}
			if (Follower.Id != Trigger.Id && GetIsNew(Steps, After, Seen, bIsThorough, WorkLeft))
			{
				Seen.FindOrAdd(Follower.Id).Add(Steps.Add(After));
			}
		}
	}
	return false;
}

double FWorldBuilderCallCheck::GetBusySeconds(const FWorldBuilderTrigger& Called)
{
	return FMath::Max<double>(Called.PauseSeconds, WorldBuilderCallTimes::Find(Called.Actions).Shortest);
}

bool FWorldBuilderCallCheck::GetComesTooSoon(const FWorldBuilderTrigger& Called, const FWorldBuilderTrigger& Caller,
                                             const FWorldBuilderStatementPlace& Place)
{
	if (not Called.GetCanRunAgain() || Called.bIsForObjective)
	{
		return false;
	}
	const TArray<FWorldBuilderStatement>& Actions = Caller.GetStatements(EWorldBuilderStatementRole::Action, Place.Part);
	return WorldBuilderCallTimes::GetIsSkipped(Actions, Place.Index, GetBusySeconds(Called), Called.Id == Caller.Id);
}
