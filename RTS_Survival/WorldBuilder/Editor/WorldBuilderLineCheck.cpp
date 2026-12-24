// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderLineCheck.h"

#include "Algo/AllOf.h"
#include "Algo/AnyOf.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderBlocks.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderStatementTable.h"

#define LOCTEXT_NAMESPACE "WorldBuilderLineCheck"

namespace WorldBuilderLineCheckPrivate
{
	using EKind = EWorldBuilderStatementKind;
	using EField = EWorldBuilderField;
	using FProblems = TArray<FWorldBuilderLineProblem>;

	constexpr bool bError = true;
	constexpr bool bAdvice = false;

	/** @return Whether a line between two marks is on; a mark of an inner If/Then/Else is no line of its own. */
	bool GetHasLine(const TArray<FWorldBuilderStatement>& Actions, const int32 After, const int32 Before)
	{
		for (int32 Line = After + 1; Line < Before; ++Line)
		{
			if (Actions[Line].bIsEnabled && not WorldBuilderBlocks::GetIsInnerMark(Actions[Line].Kind))
			{
				return true;
			}
		}
		return false;
	}

	void CheckBlock(const TArray<FWorldBuilderStatement>& Actions, const int32 If, FProblems& Problems)
	{
		const WorldBuilderBlocks::FBlock Block = WorldBuilderBlocks::Find(Actions, If);
		if (not Actions.IsValidIndex(Block.End))
		{
			return;
		}
		if (not GetHasLine(Actions, Block.If, Block.Then))
		{
			Problems.Add({LOCTEXT("NoCondition", "The If has no condition, so Then always runs."), bAdvice});
		}
		if (not GetHasLine(Actions, Block.Then, Block.Else) && not GetHasLine(Actions, Block.Else, Block.End))
		{
			Problems.Add({LOCTEXT("NoAction", "The If has no action in Then or Else."), bAdvice});
		}
	}

	/** A line that names the unit that set the trigger off needs an event that has one. */
	void CheckCause(const FWorldBuilderMission& Mission, const FWorldBuilderTrigger& Trigger, const FWorldBuilderStatement& Statement,
	                FProblems& Problems)
	{
		TArray<EKind> Events;
		for (const FWorldBuilderStatement& Event : Trigger.Events)
		{
			if (Event.bIsEnabled)
			{
				Events.Add(Event.Kind);
			}
		}
		const auto GetGivesCause = [](const EKind Kind) { return WorldBuilderStatements::Get(Kind).bGivesCause; };
		if (not Algo::AnyOf(Events, GetGivesCause))
		{
			Problems.Add({LOCTEXT("NoCause", "Names the unit that set this off, but no event of the trigger is about a unit."), bError});
			return;
		}
		if (not Algo::AllOf(Events, GetGivesCause))
		{
			Problems.Add({
				LOCTEXT("SometimesCause", "Names the unit that set this off, but not every event of the trigger is about a unit."), bAdvice
			});
		}
		const bool bIsRunByOther = Algo::AnyOf(Mission.Triggers, [&Trigger](const FWorldBuilderTrigger& Other)
		{
			return Other.GetHasAction(EKind::RunTrigger, EField::Trigger, Trigger.Id);
		});
		if (bIsRunByOther)
		{
			Problems.Add({LOCTEXT("CalledCause", "Does nothing when another trigger runs this one: then no unit set it off."), bAdvice});
		}
		const bool bNeedsLiving = Statement.Kind == EKind::DestroyTarget || Statement.Kind == EKind::OrderAttack
			|| Statement.Kind == EKind::OrderRetreat || Statement.Kind == EKind::OrderDigIn || Statement.Kind == EKind::MarkTarget
			|| Statement.Kind == EKind::PromoteTarget || Statement.Kind == EKind::RepairTarget || Statement.Kind == EKind::StopTarget;
		const bool bIsAlwaysGone = Algo::AllOf(Events, [&GetGivesCause](const EKind Kind)
		{
			return Kind == EKind::TargetDestroyed || not GetGivesCause(Kind);
		});
		if (bNeedsLiving && bIsAlwaysGone && Statement.TargetKey == WorldBuilderFields::Cause)
		{
			Problems.Add({LOCTEXT("GoneCause", "What set this off is destroyed already, so this does nothing."), bAdvice});
		}
	}

	bool GetIsTrue(const FWorldBuilderStatement& Statement, const int32 Value)
	{
		switch (Statement.Compare)
		{
		case EWorldBuilderCompare::AtMost: return Value <= Statement.Value;
		case EWorldBuilderCompare::Exactly: return Value == Statement.Value;
		default: return Value >= Statement.Value;
		}
	}

	/** A line that takes something back needs another one that brings it. */
	void CheckUndo(const FWorldBuilderMission& Mission, const FWorldBuilderStatement& Statement, FProblems& Problems)
	{
		EKind Starts = EKind::Count;
		switch (Statement.Kind)
		{
		case EKind::HideCountdown: Starts = EKind::ShowCountdown; break;
		case EKind::StopMusic: Starts = EKind::PlayMusic; break;
		case EKind::UnmarkTarget: Starts = EKind::MarkTarget; break;
		default: return;
		}
		// Both name the same target, or none at all when they have no such field.
		const bool bCanTell = Statement.Kind != EKind::UnmarkTarget
			|| (Statement.TargetKey != INDEX_NONE && Statement.TargetKey != WorldBuilderFields::Cause);
		const auto GetStarts = [Starts, &Statement](const FWorldBuilderTrigger& Trigger)
		{
			return Trigger.bIsEnabled && Algo::AnyOf(FWorldBuilderTrigger::GetLists(), [&](const FWorldBuilderStatementList& List)
			{
				return Trigger.GetStatements(List.Role, List.Part).ContainsByPredicate([&](const FWorldBuilderStatement& Each)
				{
					const bool bIsMarkOfCause = Each.TargetKey == WorldBuilderFields::Cause && Starts == EKind::MarkTarget;
					return Each.bIsEnabled && Each.Kind == Starts && (Each.TargetKey == Statement.TargetKey || bIsMarkOfCause);
				});
			});
		};
		if (bCanTell && not Algo::AnyOf(Mission.Triggers, GetStarts))
		{
			Problems.Add({LOCTEXT("NothingToUndo", "No action of the map has started this."), bAdvice});
		}
	}

	/** What a line asks of its objective, its force or its number. */
	void CheckValues(const FWorldBuilderMission& Mission, const FWorldBuilderStatement& Statement, FProblems& Problems)
	{
		const bool bAddsTime = Statement.Kind == EKind::AddObjectiveTime && Mission.Objectives.IsValidIndex(Statement.Objective);
		if (bAddsTime && not Mission.Objectives[Statement.Objective].GetCountsTime())
		{
			Problems.Add({LOCTEXT("NoTime", "This objective has no time."), bError});
		}
		const FWorldBuilderGroup* const Force = Statement.Kind == EKind::ShowRoute ? Mission.FindGroup(Statement.TargetKey) : nullptr;
		if (Force && not Force->GetHasWay())
		{
			Problems.Add({LOCTEXT("NoRoute", "This force goes nowhere, so there is no route to show."), bError});
		}
		if (Statement.Kind == EKind::FlyCamera && WorldBuilderShots::ListFlight(Mission.Shots, Statement.Number).IsEmpty())
		{
			Problems.Add({FText::Format(LOCTEXT("NoShots", "Flight {0} has no shots: give it some under Intro."), Statement.Number), bError});
		}
		const bool bCountsSide = Statement.Kind == EKind::SideHasUnits || Statement.Kind == EKind::SideHasKind;
		if (bCountsSide && Statement.Compare == EWorldBuilderCompare::AtLeast && Statement.Number == 0)
		{
			Problems.Add({LOCTEXT("AlwaysTrue", "\"At least 0\" is always true."), bAdvice});
		}
	}

	void CheckVariableEvent(const FWorldBuilderMission& Mission, const FWorldBuilderStatement& Event, FProblems& Problems)
	{
		const FWorldBuilderVariable* const Variable = WorldBuilderVariables::Find(Mission.Variables, Event.VariableId);
		if (not Variable)
		{
			return;
		}
		const bool bIsChanged = Algo::AnyOf(Mission.Triggers, [Variable](const FWorldBuilderTrigger& Trigger)
		{
			return Trigger.GetHasAction(EKind::SetVariable, EField::Variable, Variable->Id)
				|| Trigger.GetHasAction(EKind::ChangeVariable, EField::Variable, Variable->Id);
		});
		if (not bIsChanged)
		{
			Problems.Add({LOCTEXT("NeverChanged", "No action changes this variable."), bAdvice});
		}
		else if (GetIsTrue(Event, Variable->Start))
		{
			Problems.Add({
				LOCTEXT("TrueAtStart", "True from the start of the match, so it only happens after the variable has had another number."),
				bAdvice
			});
		}
	}
}

TArray<FWorldBuilderLineProblem> WorldBuilderLineCheck::Find(const FWorldBuilderMission& Mission, const FWorldBuilderTrigger& Trigger,
                                                             const FWorldBuilderStatementPlace& Place)
{
	using namespace WorldBuilderLineCheckPrivate;
	const TArray<FWorldBuilderStatement>& Statements = Trigger.GetStatements(Place.Role, Place.Part);
	const FWorldBuilderStatement& Statement = Statements[Place.Index];
	const FWorldBuilderStatementInfo& Info = WorldBuilderStatements::Get(Statement.Kind);
	FProblems Problems;
	if (Statement.Kind == EKind::IfBlock)
	{
		CheckBlock(Statements, Place.Index, Problems);
	}
	if (Statement.Kind == EKind::VariableReaches)
	{
		CheckVariableEvent(Mission, Statement, Problems);
	}
	CheckUndo(Mission, Statement, Problems);
	CheckValues(Mission, Statement, Problems);
	const bool bNamesCause = Algo::AnyOf(Info.Fields, [&Statement](const FWorldBuilderFieldInfo& Field)
	{
		return WorldBuilderFields::GetIsCause(Field.Field, Statement.GetKey(Field.Field));
	});
	if (bNamesCause)
	{
		CheckCause(Mission, Trigger, Statement, Problems);
	}
	return Problems;
}

#undef LOCTEXT_NAMESPACE
