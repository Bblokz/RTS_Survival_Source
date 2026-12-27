// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderOwnIds.h"

#include "WorldBuilderEventValues.h"
#include "WorldBuilderStatementTable.h"
#include "WorldBuilderTrigger.h"
#include "WorldBuilderVariableText.h"

namespace WorldBuilderOwnIdsPrivate
{
	using EKind = EWorldBuilderStatementKind;
	using ERole = EWorldBuilderStatementRole;

	bool GetIsEvent(const FWorldBuilderStatement& Statement) { return WorldBuilderStatements::Get(Statement.Kind).Role == ERole::Event; }

	/** Calls the visitor for each line that can have a number, from top to bottom. */
	void ForEachOwner(const FWorldBuilderTrigger& Trigger, const TFunctionRef<void(const FWorldBuilderStatement&)> Visitor)
	{
		for (const FWorldBuilderStatementList& List : FWorldBuilderTrigger::GetLists())
		{
			for (const FWorldBuilderStatement& Statement : Trigger.GetStatements(List.Role, List.Part))
			{
				if (WorldBuilderOwnIds::GetHasOwn(Statement))
				{
					Visitor(Statement);
				}
			}
		}
	}

	int32 FindHighest(const FWorldBuilderTrigger& Trigger)
	{
		int32 Highest = 0;
		ForEachOwner(Trigger, [&Highest](const FWorldBuilderStatement& Statement) { Highest = FMath::Max(Highest, Statement.EventId); });
		return Highest;
	}

	/** Lets a line name other numbers. @param Change Of an action that brings units, or of an event. */
	void ChangeNamed(FWorldBuilderStatement& Line, const TFunctionRef<int32(int32 Id, bool bIsEvent)> Change)
	{
		WorldBuilderStatements::ForEachKey(Line, [&Change](const EWorldBuilderField Field, int32& Key)
		{
			if (WorldBuilderFields::GetIsMade(Field, Key))
			{
				constexpr bool bIsEvent = false;
				const int32 Id = Change(WorldBuilderFields::GetMadeOf(Key), bIsEvent);
				Key = Id == INDEX_NONE ? INDEX_NONE : WorldBuilderFields::GetKeyOfMade(Id);
			}
		});
		Line.Text = WorldBuilderVariableTexts::Replace(Line.Text, [&Change](int32, const int32 Mark) -> TOptional<FString>
		{
			const int32 Made = WorldBuilderFields::GetMadeOf(WorldBuilderVariableTexts::GetEventKey(Mark));
			if (Made == INDEX_NONE)
			{
				return {};
			}
			constexpr bool bIsEvent = false;
			const int32 Id = Change(Made, bIsEvent);
			return Id == INDEX_NONE ? FString()
			                        : WorldBuilderVariableTexts::MakeMark(WorldBuilderVariableTexts::GetIdOfEvent(WorldBuilderFields::GetKeyOfMade(Id)));
		});
		if (Line.Kind == EKind::EventWas && Line.EventId != INDEX_NONE)
		{
			constexpr bool bIsEvent = true;
			Line.EventId = Change(Line.EventId, bIsEvent);
		}
	}
}

bool WorldBuilderOwnIds::GetHasOwn(const FWorldBuilderStatement& Statement)
{
	return WorldBuilderStatements::GetCanHaveExtra(Statement.Kind, EWorldBuilderField::Event);
}

bool WorldBuilderOwnIds::GetNamesOwn(const FWorldBuilderStatement& Statement)
{
	bool bNames = Statement.Kind == EWorldBuilderStatementKind::EventWas && Statement.EventId != INDEX_NONE;
	WorldBuilderEventValues::ForEachIn(Statement, [&bNames](const int32 Key, bool)
	{
		bNames |= WorldBuilderFields::GetMadeOf(Key) != INDEX_NONE;
	});
	return bNames || WorldBuilderFields::GetMadeOf(Statement.ElsePlaceKey) != INDEX_NONE
		|| WorldBuilderFields::GetMadeOf(Statement.ElseTargetKey) != INDEX_NONE;
}

int32 WorldBuilderOwnIds::Get(const FWorldBuilderTrigger& Trigger, const FWorldBuilderStatement& Statement)
{
	using namespace WorldBuilderOwnIdsPrivate;
	if (Statement.EventId != INDEX_NONE || not GetHasOwn(Statement))
	{
		return GetHasOwn(Statement) ? Statement.EventId : INDEX_NONE;
	}
	int32 Next = FindHighest(Trigger);
	int32 Found = INDEX_NONE;
	ForEachOwner(Trigger, [&Next, &Found, &Statement](const FWorldBuilderStatement& Each)
	{
		Next += Each.EventId == INDEX_NONE ? 1 : 0;
		Found = &Each == &Statement ? Next : Found;
	});
	return Found;
}

void WorldBuilderOwnIds::Give(FWorldBuilderTrigger& Trigger)
{
	int32 Next = WorldBuilderOwnIdsPrivate::FindHighest(Trigger);
	for (const FWorldBuilderStatementList& List : FWorldBuilderTrigger::GetLists())
	{
		for (FWorldBuilderStatement& Statement : Trigger.GetStatements(List.Role, List.Part))
		{
			const bool bNeedsOne = GetHasOwn(Statement) && Statement.EventId == INDEX_NONE;
			Statement.EventId = bNeedsOne ? ++Next : Statement.EventId;
		}
	}
}

const FWorldBuilderStatement* WorldBuilderOwnIds::Find(const FWorldBuilderTrigger& Trigger, const int32 Id, const bool bIsEvent)
{
	using namespace WorldBuilderOwnIdsPrivate;
	const FWorldBuilderStatement* Found = nullptr;
	ForEachOwner(Trigger, [&Trigger, &Found, Id, bIsEvent](const FWorldBuilderStatement& Statement)
	{
		const bool bCanBe = not Found && Id != INDEX_NONE && GetIsEvent(Statement) == bIsEvent;
		Found = bCanBe && Get(Trigger, Statement) == Id ? &Statement : Found;
	});
	return Found;
}

void WorldBuilderOwnIds::Renew(TArray<FWorldBuilderStatement>& Lines, const FWorldBuilderTrigger& Trigger, const bool bIsFromElsewhere)
{
	using namespace WorldBuilderOwnIdsPrivate;
	int32 Next = FindHighest(Trigger);
	TMap<int32, int32> NewIds;
	for (FWorldBuilderStatement& Line : Lines)
	{
		if (GetHasOwn(Line) && Line.EventId != INDEX_NONE)
		{
			NewIds.Add(Line.EventId, ++Next);
			Line.EventId = Next;
		}
	}
	for (FWorldBuilderStatement& Line : Lines)
	{
		ChangeNamed(Line, [&NewIds, bIsFromElsewhere](const int32 Id, bool)
		{
			const int32* const NewId = NewIds.Find(Id);
			return NewId ? *NewId : bIsFromElsewhere ? INDEX_NONE : Id;
		});
	}
}

void WorldBuilderOwnIds::ForgetMissing(FWorldBuilderTrigger& Trigger)
{
	using namespace WorldBuilderOwnIdsPrivate;
	TMap<int32, bool> AreEvents;
	for (const FWorldBuilderStatementList& List : FWorldBuilderTrigger::GetLists())
	{
		for (FWorldBuilderStatement& Statement : Trigger.GetStatements(List.Role, List.Part))
		{
			if (not GetHasOwn(Statement) || Statement.EventId == INDEX_NONE)
			{
				continue;
			}
			const bool bIsTaken = AreEvents.Contains(Statement.EventId);
			// New lines get higher numbers, which must be possible as well. Only a changed file has numbers near the largest.
			constexpr int32 HighestInFile = WorldBuilderTriggerLimits::MaxId / 2;
			const bool bIsPossible = Statement.EventId > 0 && Statement.EventId <= HighestInFile;
			Statement.EventId = bIsTaken || not bIsPossible ? INDEX_NONE : Statement.EventId;
			if (Statement.EventId != INDEX_NONE)
			{
				AreEvents.Add(Statement.EventId, GetIsEvent(Statement));
			}
		}
	}
	Trigger.ForEachStatement([&AreEvents](FWorldBuilderStatement& Statement)
	{
		ChangeNamed(Statement, [&AreEvents](const int32 Id, const bool bIsEvent)
		{
			const bool* const bIsOfEvent = AreEvents.Find(Id);
			return bIsOfEvent && *bIsOfEvent == bIsEvent ? Id : INDEX_NONE;
		});
	});
}

void WorldBuilderOwnIds::ForgetMissing(TArray<FWorldBuilderStatement>& Lines, const FWorldBuilderTrigger& Trigger)
{
	using namespace WorldBuilderOwnIdsPrivate;
	for (FWorldBuilderStatement& Line : Lines)
	{
		ChangeNamed(Line, [&Lines, &Trigger](const int32 Id, const bool bIsEvent)
		{
			const bool bIsCopied = Lines.ContainsByPredicate([Id, bIsEvent](const FWorldBuilderStatement& Each)
			{
				return GetHasOwn(Each) && Each.EventId == Id && GetIsEvent(Each) == bIsEvent;
			});
			// A line that is named has its number written down; one that would only be next in turn is another line.
			const FWorldBuilderStatement* const Named = Find(Trigger, Id, bIsEvent);
			return bIsCopied || (Named && Named->EventId == Id) ? Id : INDEX_NONE;
		});
	}
}
