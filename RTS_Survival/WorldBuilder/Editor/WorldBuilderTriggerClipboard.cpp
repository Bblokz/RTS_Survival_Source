// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderTriggerClipboard.h"

#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderFilmList.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderOwnIds.h"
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

	/** @return The id of the variable with this name and type, which is added when there is none; INDEX_NONE without room for it. */
	int32 FindOrAdd(TArray<FWorldBuilderVariable>& Variables, const FWorldBuilderVariable& Wanted)
	{
		const FWorldBuilderVariable* const Same = Variables.FindByPredicate([&Wanted](const FWorldBuilderVariable& Each)
		{
			return Each.Name == Wanted.Name && Each.Type == Wanted.Type;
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
		Added.Name = WorldBuilderVariables::MakeName(Variables, Wanted.Name, Added.Id);
		// It was something of the other map.
		Added.StartKey = INDEX_NONE;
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
	M_From = M_Map;
	bM_IsFromOtherMap = false;
}

void FWorldBuilderTriggerClipboard::Take(const FWorldBuilderTrigger& Trigger, const FWorldBuilderMission& Mission)
{
	M_Lines.Reset();
	M_Trigger = Trigger;
	Remember(Mission);
}

void FWorldBuilderTriggerClipboard::Take(const TArray<FWorldBuilderStatement>& Lines, const FWorldBuilderMission& Mission,
                                         const int32 TriggerId)
{
	M_Trigger.Reset();
	M_Lines = Lines;
	M_LinesOf = TriggerId;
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
	const int32 OwnId = M_Trigger.IsSet() ? M_Trigger->Id : M_LinesOf;
	ForEachLine([OwnId](FWorldBuilderStatement& Line)
	{
		WorldBuilderStatements::ForgetHiddenPlace(Line);
		WorldBuilderStatements::ForEachKey(Line, [OwnId](const EWorldBuilderField Field, int32& Key)
		{
			const bool bIsItself = Field == EWorldBuilderField::Trigger && Key == OwnId;
			const bool bIsOwn = Field == EWorldBuilderField::Event || WorldBuilderFields::GetIsVariable(Field);
			const bool bStays = bIsItself || bIsOwn || WorldBuilderFields::GetIsOfMatch(Field, Key);
			Key = bStays ? Key : WorldBuilderFields::GetLost(Field, Key);
		});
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
		WorldBuilderStatements::ForEachKey(Line, [this, &Mission, OwnId](const EWorldBuilderField Field, int32& Key)
		{
			// One that was cut still names itself.
			const bool bIsNoTrigger = Field == EWorldBuilderField::Trigger && Key != OwnId && not WorldBuilderTriggers::Find(Mission, Key);
			// A new film can get the number of a deleted one.
			const bool bIsNoFilm = Field == EWorldBuilderField::Film && not WorldBuilderFilmList::GetHasPieces(Mission, Key);
			const bool bIsOfVariable = WorldBuilderFields::GetIsOfVariable(Field, Key);
			const int32 VariableId = bIsOfVariable ? WorldBuilderFields::GetVariableOf(Key) : Key;
			const bool bIsNoVariable = (bIsOfVariable || WorldBuilderFields::GetIsVariable(Field))
				&& not WorldBuilderVariables::Find(M_Variables, VariableId);
			Key = bIsNoTrigger || bIsNoFilm || bIsNoVariable ? INDEX_NONE : Key;
		});
		WorldBuilderVariableTexts::ForgetMissing(Line.Text, M_Variables);
	});
}

void FWorldBuilderTriggerClipboard::ForgetDeletedLines(const FWorldBuilderMission& Mission)
{
	const FWorldBuilderTrigger* const Trigger = WorldBuilderTriggers::Find(Mission, M_LinesOf);
	// Another trigger can get the number of a deleted one.
	M_LinesOf = Trigger ? M_LinesOf : INDEX_NONE;
	if (M_Trigger.IsSet() || not Trigger)
	{
		return;
	}
	// With the lines of the trigger that are still there around them, only names of lines that are gone get lost.
	WorldBuilderOwnIds::ForgetMissing(M_Lines, *Trigger);
}

void FWorldBuilderTriggerClipboard::FollowBrought(const TArray<FWorldBuilderVariable>& Variables)
{
	for (int32 Index = M_Brought.Num() - 1; Index >= 0; --Index)
	{
		FBrought& Each = M_Brought[Index];
		if (Each.To != M_Map)
		{
			continue;
		}
		const FWorldBuilderVariable* const Here = WorldBuilderVariables::Find(Variables, Each.NewId);
		if (not Here)
		{
			M_Brought.RemoveAt(Index);
			continue;
		}
		Each.NewName = Here->Name;
	}
}

void FWorldBuilderTriggerClipboard::Follow(const FWorldBuilderMission& Mission)
{
	FollowBrought(Mission.Variables);
	if (GetIsEmpty() || bM_IsFromOtherMap)
	{
		return;
	}
	const TArray<FWorldBuilderObjective> Before = MoveTemp(M_Objectives);
	const TArray<FWorldBuilderObjective>& Now = Mission.Objectives;
	Remember(Mission);
	ForgetDeleted(Mission);
	ForgetDeletedLines(Mission);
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
	// No source of a number names an objective.
	ForEachLine([&FollowOne](FWorldBuilderStatement& Line) { FollowOne(Line.Objective); });
	if (M_Trigger.IsSet())
	{
		FollowOne(M_Trigger->Objective);
	}
}

// ------------------------------------------------------------------------------------------------------- Variables

TArray<FWorldBuilderVariable> FWorldBuilderTriggerClipboard::FitVariables(const TArray<FWorldBuilderVariable>& Present,
                                                                          FWorldBuilderTrigger& Pasted)
{
	TArray<FWorldBuilderStatement*> Lines;
	Pasted.ForEachStatement([&Lines](FWorldBuilderStatement& Line) { Lines.Add(&Line); });
	return FitLines(Present, Lines);
}

TArray<FWorldBuilderVariable> FWorldBuilderTriggerClipboard::FitVariables(const TArray<FWorldBuilderVariable>& Present,
                                                                          TArray<FWorldBuilderStatement>& Pasted)
{
	TArray<FWorldBuilderStatement*> Lines;
	for (FWorldBuilderStatement& Line : Pasted)
	{
		Lines.Add(&Line);
	}
	return FitLines(Present, Lines);
}

int32 FWorldBuilderTriggerClipboard::FindBrought(const TArray<FWorldBuilderVariable>& Variables, const FWorldBuilderVariable& Old) const
{
	for (const FBrought& Each : M_Brought)
	{
		const bool bIsOfOld = Each.OldId == Old.Id && Each.OldName.Equals(Old.Name, ESearchCase::CaseSensitive);
		const FWorldBuilderVariable* const Here = bIsOfOld && Each.From == M_From && Each.To == M_Map
			                                          ? WorldBuilderVariables::Find(Variables, Each.NewId) : nullptr;
		// After an undo another variable can have the number.
		if (Here && Here->Type == Old.Type && Here->Name.Equals(Each.NewName, ESearchCase::CaseSensitive))
		{
			return Here->Id;
		}
	}
	return INDEX_NONE;
}

TArray<FWorldBuilderVariable> FWorldBuilderTriggerClipboard::FitLines(const TArray<FWorldBuilderVariable>& Present,
                                                                      const TArray<FWorldBuilderStatement*>& Lines)
{
	if (not bM_IsFromOtherMap)
	{
		return {};
	}
	TArray<FWorldBuilderVariable> All = Present;
	// One that was added may have another name here, so it cannot be found by its name a second time.
	TMap<int32, int32> NewIds;
	const auto FindHere = [this, &All, &NewIds](const int32 OldId)
	{
		if (const int32* const NewId = NewIds.Find(OldId))
		{
			return *NewId;
		}
		const FWorldBuilderVariable* const Old = WorldBuilderVariables::Find(M_Variables, OldId);
		const int32 Brought = Old ? FindBrought(All, *Old) : INDEX_NONE;
		if (Brought != INDEX_NONE)
		{
			return NewIds.Add(OldId, Brought);
		}
		const int32 Before = All.Num();
		const int32 NewId = Old ? WorldBuilderTriggerClipboardPrivate::FindOrAdd(All, *Old) : INDEX_NONE;
		if (All.Num() > Before)
		{
			M_Brought.Add({M_From, M_Map, OldId, Old->Name, NewId, All.Last().Name});
		}
		return NewIds.Add(OldId, NewId);
	};
	for (FWorldBuilderStatement* const Line : Lines)
	{
		WorldBuilderStatements::ForEachKey(*Line, [&FindHere](const EWorldBuilderField Field, int32& Key)
		{
			if (WorldBuilderFields::GetIsVariable(Field))
			{
				Key = FindHere(Key);
				return;
			}
			if (WorldBuilderFields::GetIsOfVariable(Field, Key))
			{
				const int32 Id = FindHere(WorldBuilderFields::GetVariableOf(Key));
				Key = Id == INDEX_NONE ? INDEX_NONE : WorldBuilderFields::GetKeyOfVariable(Id);
			}
		});
		Line->Text = WorldBuilderVariableTexts::Replace(Line->Text, [this, &FindHere](int32, const int32 OldId) -> TOptional<FString>
		{
			if (WorldBuilderVariableTexts::GetEventKey(OldId) != INDEX_NONE)
			{
				return {};
			}
			const int32 Id = FindHere(OldId);
			if (Id != INDEX_NONE)
			{
				return WorldBuilderVariableTexts::MakeMark(Id);
			}
			// Without room for the variable its name stays as plain words, so that the gap in the text can be seen.
			const FWorldBuilderVariable* const Old = WorldBuilderVariables::Find(M_Variables, OldId);
			return Old ? FString::Printf(TEXT("[%s]"), *Old->Name) : FString();
		});
		// The mark of a variable with a larger number is longer.
		WorldBuilderStatements::KeepWithinLimits(*Line);
	}
	return TArray<FWorldBuilderVariable>(All.GetData() + Present.Num(), All.Num() - Present.Num());
}
