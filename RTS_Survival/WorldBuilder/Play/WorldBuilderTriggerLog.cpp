// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderTriggerLog.h"

#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"

FWorldBuilderTriggerLog::FWorldBuilderTriggerLog(const TSharedRef<FWorldBuilderDocument>& Map, const int32 FirstTrigger)
	: M_Triggers(Map->Mission.Triggers)
	, M_Map(Map)
	, M_MapId(Map->Header.Id)
	, M_FirstTrigger(FirstTrigger)
{
}

FWorldBuilderTriggerLog FWorldBuilderTriggerLog::MakeEmpty() const
{
	FWorldBuilderTriggerLog Empty = *this;
	Empty.M_Lines.Reset();
	Empty.M_Dropped = 0;
	return Empty;
}

FWorldBuilderTriggerLogLine* FWorldBuilderTriggerLog::FindSame(const EWorldBuilderTriggerLogKind Kind, const int32 Trigger,
                                                               const int32 Statement)
{
	bool bIsLatest = true;
	for (int32 Index = M_Lines.Num() - 1; Index >= 0; --Index)
	{
		FWorldBuilderTriggerLogLine& Line = M_Lines[Index];
		if (Line.Trigger != Trigger)
		{
			continue;
		}
		const bool bIsNear = Index >= M_Lines.Num() - RepeatLines;
		// Many triggers can wait in vain by turns.
		const bool bStillWaits = bIsLatest && Kind == EWorldBuilderTriggerLogKind::Held;
		if (Line.Kind == Kind && Line.Statement == Statement && (bIsNear || bStillWaits))
		{
			return &Line;
		}
		bIsLatest = false;
	}
	return nullptr;
}

bool FWorldBuilderTriggerLog::Add(const EWorldBuilderTriggerLogKind Kind, const int32 Trigger, const float Seconds, const int32 Statement)
{
	if (FWorldBuilderTriggerLogLine* const Same = FindSame(Kind, Trigger, Statement))
	{
		++Same->Times;
		Same->LastSeconds = Seconds;
		return false;
	}
	if (M_Lines.Num() >= MaxLines)
	{
		M_Lines.RemoveAt(0);
		++M_Dropped;
	}
	FWorldBuilderTriggerLogLine& Line = M_Lines.AddDefaulted_GetRef();
	Line.Kind = Kind;
	Line.Trigger = Trigger;
	Line.Statement = Statement;
	Line.Seconds = Seconds;
	Line.LastSeconds = Seconds;
	return true;
}

const FWorldBuilderTrigger* FWorldBuilderTriggerLog::FindTrigger(const FWorldBuilderTriggerLogLine& Line) const
{
	return M_Triggers.IsValidIndex(Line.Trigger) ? &M_Triggers[Line.Trigger] : nullptr;
}

const FWorldBuilderStatement* FWorldBuilderTriggerLog::FindCondition(const FWorldBuilderTriggerLogLine& Line) const
{
	const FWorldBuilderTrigger* const Trigger = Line.Kind == EWorldBuilderTriggerLogKind::Held ? FindTrigger(Line) : nullptr;
	return Trigger && Trigger->Conditions.IsValidIndex(Line.Statement) ? &Trigger->Conditions[Line.Statement] : nullptr;
}

const FWorldBuilderStatement* FWorldBuilderTriggerLog::FindEvent(const FWorldBuilderTriggerLogLine& Line) const
{
	const FWorldBuilderTrigger* const Trigger = Line.Kind == EWorldBuilderTriggerLogKind::Ran ? FindTrigger(Line) : nullptr;
	return Trigger && Trigger->Events.IsValidIndex(Line.Statement) ? &Trigger->Events[Line.Statement] : nullptr;
}

const FWorldBuilderStatement* FWorldBuilderTriggerLog::FindAction(const FWorldBuilderTriggerLogLine& Line) const
{
	const FWorldBuilderTrigger* const Trigger = Line.Kind == EWorldBuilderTriggerLogKind::Skipped ? FindTrigger(Line) : nullptr;
	return Trigger ? Trigger->FindAction(Line.Statement) : nullptr;
}

void FWorldBuilderTriggerLog::Follow(const FWorldBuilderMission& Mission)
{
	for (const FWorldBuilderTrigger& Played : M_Triggers)
	{
		const FWorldBuilderTrigger* const Present = WorldBuilderTriggers::Find(Mission, Played.Id);
		if (not Present)
		{
			M_Deleted.Add(Played.Id);
		}
		else if (M_Deleted.Contains(Played.Id) && *Present == Played)
		{
			// Undo has brought it back.
			M_Deleted.Remove(Played.Id);
		}
	}
}

const FWorldBuilderTrigger* FWorldBuilderTriggerLog::FindPresent(const FWorldBuilderMission& Mission,
                                                                 const FWorldBuilderTriggerLogLine& Line) const
{
	const FWorldBuilderTrigger* const Played = FindTrigger(Line);
	const FWorldBuilderTrigger* const Present = Played ? WorldBuilderTriggers::Find(Mission, Played->Id) : nullptr;
	// Undo can bring a deleted one back as it was.
	const bool bIsIt = Present && (not M_Deleted.Contains(Present->Id) || *Present == *Played);
	return bIsIt ? Present : nullptr;
}

bool FWorldBuilderTriggerLog::GetIsOf(const FWorldBuilderDocument& Map) const
{
	return M_Map.Pin().Get() == &Map;
}

// ------------------------------------------------------------------------------------------------------ Test match

void FWorldBuilderTestMatch::Plan(const TSharedRef<FWorldBuilderDocument>& Map, const int32 FirstTrigger)
{
	const int32 Place = Map->Mission.Triggers.IndexOfByPredicate([FirstTrigger](const FWorldBuilderTrigger& Trigger)
	{
		return Trigger.Id == FirstTrigger;
	});
	M_Next = MakeShared<FWorldBuilderTriggerLog>(Map, Place);
	bM_HasBegun = false;
}

TSharedPtr<FWorldBuilderTriggerLog> FWorldBuilderTestMatch::Begin(const FGuid& MapId)
{
	if (not M_Next.IsValid() || M_Next->GetMapId() != MapId)
	{
		return nullptr;
	}
	bM_HasBegun = true;
	bM_IsUnseen = true;
	M_Newest = MakeShared<FWorldBuilderTriggerLog>(M_Next->MakeEmpty());
	return M_Newest;
}

void FWorldBuilderTestMatch::HandleLevelOpened(const bool bIsOnTheWay)
{
	const bool bStays = bIsOnTheWay || bM_HasBegun;
	bM_HasBegun = false;
	if (not bStays)
	{
		M_Next.Reset();
	}
}

bool FWorldBuilderTestMatch::TakeIsUnseen()
{
	const bool bIsUnseen = bM_IsUnseen;
	bM_IsUnseen = false;
	return bIsUnseen;
}
