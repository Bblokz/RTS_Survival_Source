// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderTriggerClipboard.h"

#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderStatementTable.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderVariableText.h"

namespace WorldBuilderTriggerClipboardPrivate
{
	/** @return The place of the one objective that only the longer list has, or INDEX_NONE when they differ in another way. */
	int32 FindExtra(const TArray<FWorldBuilderObjective>& Longer, const TArray<FWorldBuilderObjective>& Shorter)
	{
		if (Longer.Num() != Shorter.Num() + 1)
		{
			return INDEX_NONE;
		}
		int32 Extra = 0;
		while (Extra < Shorter.Num() && Longer[Extra] == Shorter[Extra])
		{
			++Extra;
		}
		for (int32 Index = Extra; Index < Shorter.Num(); ++Index)
		{
			if (not (Longer[Index + 1] == Shorter[Index]))
			{
				return INDEX_NONE;
			}
		}
		return Extra;
	}

	/** @return The id of the variable with this name, which is added when there is none; INDEX_NONE without room for it. */
	int32 FindOrAdd(TArray<FWorldBuilderVariable>& Variables, const FWorldBuilderVariable& Wanted)
	{
		const FWorldBuilderVariable* const Same = Variables.FindByPredicate([&Wanted](const FWorldBuilderVariable& Each)
		{
			return Each.Name == Wanted.Name;
		});
		if (Same)
		{
			return Same->Id;
		}
		if (Variables.Num() >= WorldBuilderVariableLimits::MaxVariables)
		{
			return INDEX_NONE;
		}
		FWorldBuilderVariable Added = Wanted;
		Added.Id = WorldBuilderVariables::GetFreeId(Variables);
		Variables.Add(Added);
		return Added.Id;
	}
}

void FWorldBuilderTriggerClipboard::EnterMap(const TSharedRef<FWorldBuilderDocument>& Map)
{
	if (M_Map.Pin() == Map)
	{
		return;
	}
	if (not GetIsEmpty())
	{
		ForgetMap();
	}
	M_Map = Map;
}

void FWorldBuilderTriggerClipboard::Remember(const FWorldBuilderMission& Mission)
{
	M_Objectives = Mission.Objectives;
	M_Variables = Mission.Variables;
	bM_IsFromOtherMap = false;
}

void FWorldBuilderTriggerClipboard::Take(const FWorldBuilderTrigger& Trigger, const FWorldBuilderMission& Mission)
{
	M_Lines.Reset();
	M_Trigger = Trigger;
	Remember(Mission);
}

void FWorldBuilderTriggerClipboard::Take(const TArray<FWorldBuilderStatement>& Lines, const FWorldBuilderMission& Mission)
{
	M_Trigger.Reset();
	M_Lines = Lines;
	Remember(Mission);
}

void FWorldBuilderTriggerClipboard::ForEachLine(const TFunctionRef<void(FWorldBuilderStatement&)> Visitor)
{
	for (FWorldBuilderStatement& Line : M_Lines)
	{
		Visitor(Line);
	}
	if (M_Trigger.IsSet())
	{
		M_Trigger->ForEachStatement(Visitor);
	}
}

void FWorldBuilderTriggerClipboard::ForgetMap()
{
	const int32 OwnId = GetOwnId();
	ForEachLine([OwnId](FWorldBuilderStatement& Line)
	{
		WorldBuilderStatements::ForEachKey(Line, [OwnId](const EWorldBuilderField Field, int32& Key)
		{
			const bool bIsItself = Field == EWorldBuilderField::Trigger && Key == OwnId;
			const bool bStays = bIsItself || Field == EWorldBuilderField::Variable || WorldBuilderFields::GetIsOfMatch(Field, Key);
			Key = bStays ? Key : INDEX_NONE;
		});
		// The number of a flight cannot be empty, and here it would mean other shots.
		Line.bIsEnabled &= Line.Kind != EWorldBuilderStatementKind::FlyCamera;
	});
	if (M_Trigger.IsSet())
	{
		M_Trigger->Objective = INDEX_NONE;
	}
	M_Objectives.Reset();
	bM_IsFromOtherMap = true;
}

void FWorldBuilderTriggerClipboard::ForgetDeleted(const FWorldBuilderMission& Mission)
{
	const int32 OwnId = GetOwnId();
	ForEachLine([this, &Mission, OwnId](FWorldBuilderStatement& Line)
	{
		// One that was cut still names itself.
		const bool bIsThere = Line.TriggerId == OwnId || WorldBuilderTriggers::Find(Mission, Line.TriggerId);
		Line.TriggerId = bIsThere ? Line.TriggerId : INDEX_NONE;
		Line.VariableId = WorldBuilderVariables::Find(M_Variables, Line.VariableId) ? Line.VariableId : INDEX_NONE;
		WorldBuilderVariableTexts::ForgetMissing(Line.Text, M_Variables);
	});
}

void FWorldBuilderTriggerClipboard::Follow(const FWorldBuilderMission& Mission)
{
	if (GetIsEmpty() || bM_IsFromOtherMap)
	{
		return;
	}
	const TArray<FWorldBuilderObjective> Before = MoveTemp(M_Objectives);
	const TArray<FWorldBuilderObjective>& Now = Mission.Objectives;
	Remember(Mission);
	ForgetDeleted(Mission);
	if (Before.Num() == Now.Num())
	{
		return;
	}
	const bool bIsGone = Now.Num() < Before.Num();
	const int32 Changed = bIsGone ? WorldBuilderTriggerClipboardPrivate::FindExtra(Before, Now)
	                              : WorldBuilderTriggerClipboardPrivate::FindExtra(Now, Before);
	const auto FollowOne = [bIsGone, Changed](int32& Objective)
	{
		// An empty value is better than another objective.
		const bool bIsLost = Changed == INDEX_NONE || (bIsGone && Objective == Changed);
		const int32 Step = Objective >= Changed ? (bIsGone ? -1 : 1) : 0;
		Objective = Objective == INDEX_NONE || bIsLost ? INDEX_NONE : Objective + Step;
	};
	ForEachLine([&FollowOne](FWorldBuilderStatement& Line) { FollowOne(Line.Objective); });
	if (M_Trigger.IsSet())
	{
		FollowOne(M_Trigger->Objective);
	}
}

// ------------------------------------------------------------------------------------------------------- Variables

TArray<FWorldBuilderVariable> FWorldBuilderTriggerClipboard::FitVariables(const TArray<FWorldBuilderVariable>& Present,
                                                                          FWorldBuilderTrigger& Pasted) const
{
	TArray<FWorldBuilderStatement*> Lines;
	Pasted.ForEachStatement([&Lines](FWorldBuilderStatement& Line) { Lines.Add(&Line); });
	return FitLines(Present, Lines);
}

TArray<FWorldBuilderVariable> FWorldBuilderTriggerClipboard::FitVariables(const TArray<FWorldBuilderVariable>& Present,
                                                                          TArray<FWorldBuilderStatement>& Pasted) const
{
	TArray<FWorldBuilderStatement*> Lines;
	for (FWorldBuilderStatement& Line : Pasted)
	{
		Lines.Add(&Line);
	}
	return FitLines(Present, Lines);
}

TArray<FWorldBuilderVariable> FWorldBuilderTriggerClipboard::FitLines(const TArray<FWorldBuilderVariable>& Present,
                                                                      const TArray<FWorldBuilderStatement*>& Lines) const
{
	if (not bM_IsFromOtherMap)
	{
		return {};
	}
	TArray<FWorldBuilderVariable> All = Present;
	const auto FindHere = [this, &All](const int32 OldId)
	{
		const FWorldBuilderVariable* const Old = WorldBuilderVariables::Find(M_Variables, OldId);
		return Old ? WorldBuilderTriggerClipboardPrivate::FindOrAdd(All, *Old) : INDEX_NONE;
	};
	for (FWorldBuilderStatement* const Line : Lines)
	{
		WorldBuilderStatements::ForEachKey(*Line, [&FindHere](const EWorldBuilderField Field, int32& Key)
		{
			Key = Field == EWorldBuilderField::Variable ? FindHere(Key) : Key;
		});
		Line->Text = WorldBuilderVariableTexts::Replace(Line->Text, [&FindHere](int32, const int32 OldId) -> TOptional<FString>
		{
			const int32 Id = FindHere(OldId);
			return Id == INDEX_NONE ? FString() : WorldBuilderVariableTexts::MakeMark(Id);
		});
		// The mark of a variable with a larger number is longer.
		WorldBuilderStatements::KeepWithinLimits(*Line);
	}
	return TArray<FWorldBuilderVariable>(All.GetData() + Present.Num(), All.Num() - Present.Num());
}
