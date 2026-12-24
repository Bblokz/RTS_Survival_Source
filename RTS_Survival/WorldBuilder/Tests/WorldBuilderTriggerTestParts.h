// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderStatementTable.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderTrigger.h"

/** Short ways to make and read triggers, for every test that has some. */
namespace WorldBuilderTriggerTestParts
{
	/** @param Key Of what the statement is about: a point, force, objective or trigger. */
	inline FWorldBuilderStatement MakeStatement(const EWorldBuilderStatementKind Kind, const int32 Key = INDEX_NONE)
	{
		FWorldBuilderStatement Statement = WorldBuilderStatements::Make(Kind);
		WorldBuilderStatements::ForEachKey(Statement, [Key](EWorldBuilderField, int32& Named) { Named = Key; });
		return Statement;
	}

	inline FWorldBuilderStatement MakeWait(const float Seconds)
	{
		FWorldBuilderStatement Wait = MakeStatement(EWorldBuilderStatementKind::Wait);
		Wait.Seconds = Seconds;
		return Wait;
	}

	inline FWorldBuilderStatement MakeMessage(const TCHAR* const Words)
	{
		FWorldBuilderStatement Message = MakeStatement(EWorldBuilderStatementKind::ShowMessage);
		Message.Text = Words;
		return Message;
	}

	inline FWorldBuilderTrigger MakeTrigger(const int32 Id, const TArray<FWorldBuilderStatement>& Events,
	                                        const TArray<FWorldBuilderStatement>& Actions)
	{
		FWorldBuilderTrigger Trigger;
		Trigger.Id = Id;
		Trigger.Name = FString::Printf(TEXT("Test %d"), Id);
		Trigger.Events = Events;
		Trigger.Actions = Actions;
		return Trigger;
	}

	/** @return The first action of this kind, or an empty one when the trigger has none. */
	inline FWorldBuilderStatement FindAction(const FWorldBuilderTrigger& Trigger, const EWorldBuilderStatementKind Kind)
	{
		const FWorldBuilderStatement* const Found = Trigger.Actions.FindByPredicate([Kind](const FWorldBuilderStatement& Action)
		{
			return Action.Kind == Kind;
		});
		return Found ? *Found : MakeStatement(Kind);
	}

	inline bool GetHasEvent(const FWorldBuilderTrigger& Trigger, const EWorldBuilderStatementKind Kind)
	{
		return Trigger.Events.ContainsByPredicate([Kind](const FWorldBuilderStatement& Event) { return Event.Kind == Kind; });
	}
}
