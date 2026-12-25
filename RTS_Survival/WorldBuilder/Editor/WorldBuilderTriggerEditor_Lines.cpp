// Copyright (C) Bas Blokzijl - All rights reserved.

// The commands for the lines of a trigger. An If/Then/Else counts as one line, with everything that is in it.

#include "WorldBuilderTriggerEditor.h"

#include "Algo/AnyOf.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderBlocks.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderObjectiveTrigger.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderOwnIds.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderStatementTable.h"

#define LOCTEXT_NAMESPACE "WorldBuilderTriggerEditorLines"

namespace WorldBuilderTriggerLinesPrivate
{
	using ERole = EWorldBuilderStatementRole;
	using FStatements = TArray<FWorldBuilderStatement>;

	ERole GetRole(const FStatements& Lines)
	{
		return WorldBuilderStatements::Get(Lines[0].Kind).Role;
	}

	/** @return Whether each of the lines may stand in this part of the trigger. */
	bool GetAreAllowed(const FWorldBuilderTrigger& Trigger, const FWorldBuilderStatementPlace& Place, const FStatements& Lines)
	{
		return not Lines.ContainsByPredicate([&Trigger, &Place](const FWorldBuilderStatement& Line)
		{
			// Every condition can be asked in an If/Then/Else, also in the trigger of an objective.
			const bool bIsAsked = Place.Role == ERole::Action && WorldBuilderStatements::Get(Line.Kind).Role == ERole::Condition;
			return not bIsAsked && not WorldBuilderObjectiveTriggers::GetIsAllowed(Trigger, Place.Part, Line.Kind);
		});
	}
}

FWorldBuilderStatementPlace FWorldBuilderTriggerEditor::FindPlaceForNew(const EWorldBuilderStatementRole Role) const
{
	using namespace WorldBuilderTriggerLinesPrivate;
	const FWorldBuilderTrigger& Trigger = *GetTrigger();
	const FStatements& Chosen = Trigger.GetStatements(M_Place.Role, M_Place.Part);
	const bool bIsAmongActions = M_Place.Role == ERole::Action && Chosen.IsValidIndex(M_Place.Index);
	const int32 Line = bIsAmongActions ? WorldBuilderBlocks::FindLineForNew(Chosen, M_Place.Index, Role) : INDEX_NONE;
	if (Line != INDEX_NONE)
	{
		return {ERole::Action, Line, M_Place.Part};
	}
	const FStatements& Own = Trigger.GetStatements(Role, M_Place.Part);
	const bool bIsBelowChosen = M_Place.Role == Role && Own.IsValidIndex(M_Place.Index);
	return {Role, bIsBelowChosen ? M_Place.Index + 1 : Own.Num(), M_Place.Part};
}

bool FWorldBuilderTriggerEditor::GetCanAdd(const EWorldBuilderStatementRole Role) const
{
	const FWorldBuilderTrigger* const Trigger = GetTrigger();
	// The start and the ends of an objective are no events.
	const bool bHasRole = Trigger && (Role != EWorldBuilderStatementRole::Event || not Trigger->bIsForObjective);
	if (not bHasRole)
	{
		return false;
	}
	const FWorldBuilderStatementPlace Place = FindPlaceForNew(Role);
	return Trigger->GetStatements(Place.Role, Place.Part).Num() < FWorldBuilderTrigger::GetLimit(Place.Role);
}

bool FWorldBuilderTriggerEditor::GetCanInsert(const TArray<FWorldBuilderStatement>& Lines) const
{
	using namespace WorldBuilderTriggerLinesPrivate;
	if (not GetTrigger() || Lines.IsEmpty())
	{
		return false;
	}
	const FWorldBuilderStatementPlace Place = FindPlaceForNew(GetRole(Lines));
	FStatements Changed = GetTrigger()->GetStatements(Place.Role, Place.Part);
	Changed.Insert(Lines, Place.Index);
	return GetAreAllowed(*GetTrigger(), Place, Lines) && Changed.Num() <= FWorldBuilderTrigger::GetLimit(Place.Role)
		&& (Place.Role != ERole::Action || WorldBuilderBlocks::GetIsRight(Changed));
}

bool FWorldBuilderTriggerEditor::GetIsAllowed(const EWorldBuilderStatementKind Kind) const
{
	if (WorldBuilderBlocks::GetIsInnerMark(Kind))
	{
		// They come with the line that opens their block.
		return false;
	}
	return GetCanInsert(WorldBuilderBlocks::GetIsOpener(Kind) ? WorldBuilderBlocks::MakeEmpty(Kind)
	                                                          : TArray<FWorldBuilderStatement>{WorldBuilderStatements::Make(Kind)});
}

bool FWorldBuilderTriggerEditor::AddStatement(const EWorldBuilderStatementKind Kind)
{
	if (not GetIsAllowed(Kind))
	{
		return false;
	}
	return InsertStatements(LOCTEXT("AddStatement", "Add a line to the trigger"),
	                        WorldBuilderBlocks::GetIsOpener(Kind) ? WorldBuilderBlocks::MakeEmpty(Kind)
	                                                              : TArray<FWorldBuilderStatement>{MakeStatement(Kind)});
}

bool FWorldBuilderTriggerEditor::InsertStatements(const FText& Label, const TArray<FWorldBuilderStatement>& Lines,
                                                  const TArray<FWorldBuilderVariable>& NewVariables, const bool bIsFromElsewhere)
{
	if (not GetCanInsert(Lines))
	{
		return false;
	}
	FinishEdit();
	const FWorldBuilderStatementPlace Place = FindPlaceForNew(WorldBuilderTriggerLinesPrivate::GetRole(Lines));
	AddNeededVariables(Label, NewVariables);
	EditTrigger(Label, [&Place, &Lines, bIsFromElsewhere](FWorldBuilderTrigger& Trigger)
	{
		if (Algo::AnyOf(Lines, WorldBuilderOwnIds::GetNamesOwn))
		{
			WorldBuilderOwnIds::Give(Trigger);
		}
		TArray<FWorldBuilderStatement> Fitting = Lines;
		WorldBuilderOwnIds::Renew(Fitting, Trigger, bIsFromElsewhere);
		Trigger.GetStatements(Place.Role, Place.Part).Insert(Fitting, Place.Index);
	});
	SelectStatement(Place);
	return true;
}

TArray<FWorldBuilderStatement> FWorldBuilderTriggerEditor::ListChosenLines() const
{
	const FWorldBuilderTrigger* const Trigger = GetTrigger();
	if (not Trigger)
	{
		return {};
	}
	const TArray<FWorldBuilderStatement>& Statements = Trigger->GetStatements(M_Place.Role, M_Place.Part);
	const WorldBuilderBlocks::FLines Lines = WorldBuilderBlocks::ListTogether(Statements, M_Place.Index);
	return Lines.Num > 0 ? TArray<FWorldBuilderStatement>(Statements.GetData() + Lines.First, Lines.Num) : TArray<FWorldBuilderStatement>();
}

bool FWorldBuilderTriggerEditor::DeleteStatement()
{
	if (GetStep() != INDEX_NONE)
	{
		return RemoveStep(GetStep());
	}
	const int32 Count = ListChosenLines().Num();
	if (Count == 0)
	{
		return false;
	}
	const FWorldBuilderStatementPlace Place = M_Place;
	EditTrigger(LOCTEXT("DeleteStatement", "Delete a line of the trigger"), [&Place, Count](FWorldBuilderTrigger& Trigger)
	{
		Trigger.GetStatements(Place.Role, Place.Part).RemoveAt(Place.Index, Count);
	});
	// The line that takes its place, or the last one.
	const TArray<FWorldBuilderStatement>& Left = GetTrigger()->GetStatements(Place.Role, Place.Part);
	M_Place.Index = FMath::Min(Place.Index, Left.Num() - 1);
	M_Step = INDEX_NONE;
	const bool bIsLeaving = Left.IsValidIndex(M_Place.Index) && WorldBuilderBlocks::GetIsInnerMark(Left[M_Place.Index].Kind);
	if (bIsLeaving)
	{
		// That line is not in the same list any more, so the one above it. The screen shows no End but that of a loop.
		const int32 Above = FMath::Min(Place.Index, Left.Num()) - 1;
		const bool bIsEnd = Left[Above].Kind == EWorldBuilderStatementKind::EndBlock;
		const int32 Opener = bIsEnd ? WorldBuilderBlocks::FindAround(Left, Above).If : INDEX_NONE;
		const bool bIsHidden = Left.IsValidIndex(Opener) && not WorldBuilderBlocks::GetIsLoop(Left[Opener].Kind);
		M_Place.Index = bIsHidden ? Opener : Above;
	}
	return true;
}

bool FWorldBuilderTriggerEditor::MoveStatement(const int32 Step)
{
	const FWorldBuilderStatementPlace From = M_Place;
	TArray<FWorldBuilderStatement> Moved = GetTrigger()->GetStatements(From.Role, From.Part);
	int32 To = From.Index + Step;
	if (From.Role == EWorldBuilderStatementRole::Action)
	{
		To = WorldBuilderBlocks::Move(Moved, WorldBuilderBlocks::ListTogether(Moved, From.Index), Step);
	}
	else if (Moved.IsValidIndex(To))
	{
		Moved.Swap(From.Index, To);
	}
	if (not Moved.IsValidIndex(To))
	{
		return false;
	}
	EditTrigger(LOCTEXT("MoveStatement", "Move a line of the trigger"), [&From, &Moved](FWorldBuilderTrigger& Trigger)
	{
		Trigger.GetStatements(From.Role, From.Part) = Moved;
	});
	M_Place.Index = To;
	return true;
}

#undef LOCTEXT_NAMESPACE
