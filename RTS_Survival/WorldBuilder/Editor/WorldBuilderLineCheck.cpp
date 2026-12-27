// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderLineCheck.h"

#include "Algo/AnyOf.h"
#include "Algo/Count.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderBlocks.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderEventValues.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderNumbers.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderStatementTable.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderTriggerIndex.h"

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

	/** @return What a block without conditions does. */
	FText GetNoConditionText(const EKind Opener)
	{
		switch (Opener)
		{
		case EKind::WaitUntil: return LOCTEXT("WaitsForNothing", "Has no condition, so it does not wait.");
		case EKind::RepeatWhile: return LOCTEXT("RepeatsAlways", "Has no condition, so it never ends.");
		default: return LOCTEXT("NoCondition", "The If has no condition, so Then always runs.");
		}
	}

	/** @return Whether the line waits for something; without a condition that is on, it goes on at once. */
	bool GetIsWaitWithCondition(const TArray<FWorldBuilderStatement>& Actions, const int32 Line)
	{
		if (Actions[Line].Kind != EKind::WaitUntil)
		{
			return false;
		}
		const WorldBuilderBlocks::FBlock Wait = WorldBuilderBlocks::Find(Actions, Line);
		return GetHasLine(Actions, Wait.If, Wait.Then);
	}

	/** @return Whether a loop has a wait, or leaves itself; leaving a loop in it is no rest. */
	bool GetHasRest(const TArray<FWorldBuilderStatement>& Actions, const WorldBuilderBlocks::FBlock& Loop)
	{
		for (int32 Line = Loop.If + 1; Line < Loop.End; ++Line)
		{
			const EKind Kind = Actions[Line].Kind;
			const bool bIsLeft = Kind == EKind::LeaveLoop && WorldBuilderBlocks::FindLoop(Actions, Line) == Loop.If;
			const bool bIsRest = Kind == EKind::Wait || GetIsWaitWithCondition(Actions, Line) || bIsLeft;
			if (bIsRest && WorldBuilderBlocks::GetIsLive(Actions, Line) && not WorldBuilderBlocks::GetIsJumped(Actions, Line))
			{
				return true;
			}
		}
		return false;
	}

	void CheckBlock(const TArray<FWorldBuilderStatement>& Actions, const int32 Opener, FProblems& Problems)
	{
		const WorldBuilderBlocks::FBlock Block = WorldBuilderBlocks::Find(Actions, Opener);
		if (not Actions.IsValidIndex(Block.End))
		{
			return;
		}
		const EKind Kind = Actions[Opener].Kind;
		if (WorldBuilderBlocks::GetHasConditions(Kind) && not GetHasLine(Actions, Block.If, Block.Then))
		{
			Problems.Add({GetNoConditionText(Kind), bAdvice});
		}
		const bool bHasAction = GetHasLine(Actions, Block.Then, Block.Else) || GetHasLine(Actions, Block.Else, Block.End);
		if (Kind != EKind::WaitUntil && not bHasAction)
		{
			Problems.Add({Kind == EKind::IfBlock ? LOCTEXT("NoAction", "The If has no action in Then or Else.")
			                                     : LOCTEXT("EmptyLoop", "The loop has no action."), bAdvice});
			return;
		}
		if (Kind == EKind::RepeatForever && not GetHasRest(Actions, Block))
		{
			Problems.Add({LOCTEXT("NoRest", "Never ends and has no wait in it, so it runs many times each second."), bAdvice});
		}
	}

	/** @return Whether a wait for conditions can be over when the line runs: above it, or anywhere in a loop around both. */
	bool GetCanFollowWait(const TArray<FWorldBuilderStatement>& Actions, const int32 Line)
	{
		int32 End = Line;
		for (int32 Loop = WorldBuilderBlocks::FindLoop(Actions, Line); Loop != INDEX_NONE; Loop = WorldBuilderBlocks::FindLoop(Actions, Loop))
		{
			End = FMath::Clamp(WorldBuilderBlocks::Find(Actions, Loop).End, Line, Actions.Num());
		}
		for (int32 Each = 0; Each < End; ++Each)
		{
			if (Actions[Each].Kind == EKind::WaitUntil && WorldBuilderBlocks::GetIsLive(Actions, Each))
			{
				return true;
			}
		}
		return false;
	}

	/** Lines that only mean something in a loop or behind a wait. */
	void CheckFlow(const FWorldBuilderTrigger& Trigger, const FWorldBuilderStatement& Statement, const FWorldBuilderStatementPlace& Place,
	               FProblems& Problems)
	{
		const TArray<FWorldBuilderStatement>& Actions = Trigger.GetStatements(EWorldBuilderStatementRole::Action, Place.Part);
		const bool bIsAction = Place.Role == EWorldBuilderStatementRole::Action;
		const bool bIsInLoop = bIsAction && WorldBuilderBlocks::FindLoop(Actions, Place.Index) != INDEX_NONE;
		if (not bIsInLoop && (Statement.Kind == EKind::LeaveLoop || Statement.Kind == EKind::NextRound))
		{
			Problems.Add({LOCTEXT("InNoLoop", "Is in no loop."), bError});
		}
		const bool bCountsRounds = Statement.Numbers.ContainsByPredicate([](const FWorldBuilderNumberStep& Step)
		{
			return Step.Source.Kind == EKind::NumberOfRound;
		});
		if (bCountsRounds && not bIsInLoop)
		{
			Problems.Add({LOCTEXT("NoRound", "Uses the round of a loop, but is in no loop, so that is always 0."), bAdvice});
		}
		if (Statement.Kind == EKind::WaitRanOut && not (bIsAction && GetCanFollowWait(Actions, Place.Index)))
		{
			Problems.Add({Statement.bIsNegated ? LOCTEXT("NoWaitBeforeNot", "No \"Wait until\" stands above it, so it is always true.")
				: LOCTEXT("NoWaitBefore", "No \"Wait until\" stands above it, so it is never true."), bAdvice});
		}
	}

	/**
	 * @param Actions Each of these brings what the line waits for.
	 * @param Key What they act on, as in the index.
	 * @return Whether a trigger has one; the trigger itself only counts when something else can set it off too.
	 */
	bool GetIsBrought(const FWorldBuilderTriggerIndex& Index, const FWorldBuilderTrigger& Waiting, const FWorldBuilderStatementPlace& Place,
	                  const std::initializer_list<EKind> Actions, const int32 Key)
	{
		const auto GetIsOther = [Own = Index.FindTrigger(Waiting.Id)](const FWorldBuilderTriggerIndex::FCause& Cause)
		{
			return Cause.Trigger != Own;
		};
		bool bIsByItself = false;
		for (const EKind Action : Actions)
		{
			const TConstArrayView<FWorldBuilderTriggerIndex::FCause> Causes = Index.FindCauses(Action, Key);
			if (Algo::AnyOf(Causes, GetIsOther))
			{
				return true;
			}
			bIsByItself |= not Causes.IsEmpty();
		}
		const bool bIsOnlyEvent = Place.Role == EWorldBuilderStatementRole::Event && not Waiting.bIsForObjective
			&& Algo::CountIf(Waiting.Events, [](const FWorldBuilderStatement& Event) { return Event.bIsEnabled; }) == 1;
		return bIsByItself && (not bIsOnlyEvent || Algo::AnyOf(Index.FindCauses(EKind::RunTrigger, Waiting.Id), GetIsOther));
	}

	/** A timer stands still until an action starts it. */
	void CheckTimer(const FWorldBuilderTriggerIndex& Index, const FWorldBuilderTrigger& Waiting, const FWorldBuilderStatement& Statement,
	                const FWorldBuilderStatementPlace& Place, FProblems& Problems)
	{
		const bool bNeedsRunning = Statement.Kind == EKind::TimerEnds || Statement.Kind == EKind::ControlTimer
			|| Statement.Kind == EKind::AddTimerTime || Statement.Kind == EKind::ShowTimer || Statement.Kind == EKind::TimerHasLeft;
		const int32 Timer = Statement.GetKey(EField::TimerVariable);
		if (not bNeedsRunning || Timer == INDEX_NONE)
		{
			return;
		}
		if (not GetIsBrought(Index, Waiting, Place, {EKind::StartTimer}, Timer))
		{
			Problems.Add({LOCTEXT("NeverStarted", "No other action starts this timer."), bAdvice});
		}
	}

	/** @return Whether an action of the map fills the variable. */
	bool GetIsFilledBySome(const FWorldBuilderTriggerIndex& Index, const int32 Id)
	{
		return not Index.FindCauses(EKind::SetTextVariable, Id).IsEmpty() || not Index.FindCauses(EKind::SetPointVariable, Id).IsEmpty()
			|| not Index.FindCauses(EKind::SetUnitVariable, Id).IsEmpty();
	}

	/** A value that a line names has to come from somewhere: an event, an action above the line, or a variable that is filled. */
	void CheckValue(const FWorldBuilderMission& Mission, const FWorldBuilderTriggerIndex& Index, const FWorldBuilderTrigger& Trigger,
	                const FWorldBuilderStatementPlace& Place, const int32 Key, const bool bIsPlace, FProblems& Problems)
	{
		const int32 VariableId = WorldBuilderFields::GetVariableOf(Key);
		if (VariableId != INDEX_NONE)
		{
			const FWorldBuilderVariable* const Variable = WorldBuilderVariables::Find(Mission.Variables, VariableId);
			if (Variable && Variable->GetStartsEmpty() && not GetIsFilledBySome(Index, VariableId))
			{
				Problems.Add({FText::Format(LOCTEXT("NeverFilled", "Uses \"{0}\", which is always empty."), FText::FromString(Variable->Name)),
					bAdvice});
			}
			return;
		}
		const TArray<FWorldBuilderEventValue> Values = WorldBuilderEventValues::ListFor(Trigger, Place.Role, Place.Part, Place.Index);
		const bool bIsGiven = Values.ContainsByPredicate([Key, bIsPlace](const FWorldBuilderEventValue& Value)
		{
			return Value.Key == Key && Value.bIsPlace == bIsPlace;
		});
		if (bIsGiven)
		{
			return;
		}
		const FText Name = WorldBuilderEventValues::Describe(&Trigger, Key, bIsPlace).Name;
		if (Key == WorldBuilderFields::Picked)
		{
			Problems.Add({FText::Format(LOCTEXT("NoUnitLoop", "Uses \"{0}\", but is in no \"Repeat for each unit\"."), Name), bError});
			return;
		}
		const bool bIsMade = WorldBuilderFields::GetMadeOf(Key) != INDEX_NONE;
		Problems.Add({FText::Format(bIsMade ? LOCTEXT("NoMaker", "Uses \"{0}\", but no action above it brings them.")
		                                    : LOCTEXT("NoCause", "Uses \"{0}\", but no event of the trigger gives it."), Name), bError});
	}

	/** Most actions do nothing with what is destroyed already. */
	void CheckGone(const FWorldBuilderTrigger& Trigger, const FWorldBuilderStatement& Statement, FProblems& Problems)
	{
		const bool bIsOrder = WorldBuilderStatements::Get(Statement.Kind).FindField(EField::Attackers) != nullptr;
		const bool bNeedsLiving = bIsOrder || Statement.Kind == EKind::DestroyTarget || Statement.Kind == EKind::MarkTarget
			|| Statement.Kind == EKind::PromoteTarget || Statement.Kind == EKind::RepairTarget || Statement.Kind == EKind::StopTarget;
		const bool bIsFoeGone = Statement.Kind == EKind::OrderAttackTarget && Statement.FoeKey == WorldBuilderFields::Cause;
		if (not bNeedsLiving || (Statement.TargetKey != WorldBuilderFields::Cause && not bIsFoeGone))
		{
			return;
		}
		int32 Givers = 0;
		int32 Destroyed = 0;
		for (const FWorldBuilderStatement& Event : Trigger.Events)
		{
			constexpr bool bIsPlace = false;
			const bool bGives = Event.bIsEnabled && WorldBuilderEventValues::GetGives(Event.Kind, WorldBuilderFields::Cause, bIsPlace);
			Givers += bGives ? 1 : 0;
			Destroyed += bGives && (Event.Kind == EKind::TargetDestroyed || Event.Kind == EKind::AnyLost) ? 1 : 0;
		}
		if (Givers > 0 && Givers == Destroyed)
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
	void CheckUndo(const FWorldBuilderTriggerIndex& Index, const FWorldBuilderStatement& Statement, FProblems& Problems)
	{
		EKind Starts = EKind::Count;
		switch (Statement.Kind)
		{
		case EKind::HideCountdown: Starts = EKind::ShowCountdown; break;
		case EKind::StopMusic: Starts = EKind::PlayMusic; break;
		case EKind::UnmarkTarget: Starts = EKind::MarkTarget; break;
		case EKind::HideTimer: Starts = EKind::ShowTimer; break;
		default: return;
		}
		const bool bIsMark = Statement.Kind == EKind::UnmarkTarget;
		const bool bIsTimer = Statement.Kind == EKind::HideTimer;
		const int32 Key = bIsMark ? Statement.TargetKey
			                  : bIsTimer ? Statement.GetKey(EField::TimerVariable)
			                  : FWorldBuilderTriggerIndex::AnyKey;
		// A mark at a target that only the match knows can be at any target.
		const bool bCanTell = Key != INDEX_NONE && not (bIsMark && (WorldBuilderFields::GetIsOfMatch(EField::Target, Key)
			|| not Index.FindCauses(Starts, FWorldBuilderTriggerIndex::AnyKey).IsEmpty()));
		if (bCanTell && Index.FindCauses(Starts, Key).IsEmpty())
		{
			Problems.Add({LOCTEXT("NothingToUndo", "No action of the map has started this."), bAdvice});
		}
	}

	/** @return Whether only the match knows the place of an action, so that its mark belongs to the trigger. */
	bool GetIsPlaceOfMatch(const FWorldBuilderStatement& Statement)
	{
		return Statement.Place.Kind != EWorldBuilderPlaceKind::Point || WorldBuilderFields::GetIsOfMatch(EField::Place, Statement.PointKey);
	}

	/** A trigger can only remove marks at such places that it has put there itself. */
	void CheckUnmark(const FWorldBuilderTrigger& Trigger, const FWorldBuilderStatement& Statement, FProblems& Problems)
	{
		if (Statement.Kind != EKind::UnmarkPlace || not GetIsPlaceOfMatch(Statement))
		{
			return;
		}
		const bool bHasMark = Algo::AnyOf(FWorldBuilderTrigger::GetLists(), [&Trigger](const FWorldBuilderStatementList& List)
		{
			return Trigger.GetStatements(List.Role, List.Part).ContainsByPredicate([](const FWorldBuilderStatement& Each)
			{
				return Each.bIsEnabled && Each.Kind == EKind::MarkPlace && GetIsPlaceOfMatch(Each);
			});
		});
		if (not bHasMark)
		{
			Problems.Add({LOCTEXT("NoOwnMark", "Only removes marks that this trigger has put at such a place, and it has put none. "
			                      "Use a point for marks of other triggers."), bAdvice});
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
		const bool bCountsSide = Statement.Kind == EKind::SideHasUnits || Statement.Kind == EKind::SideHasKind
			|| Statement.Kind == EKind::UnitsInRegion || Statement.Kind == EKind::MatchingUnitsInRegion;
		const bool bIsCounted = WorldBuilderNumbers::GetIsCalculated(Statement, EField::Number);
		if (bCountsSide && not bIsCounted && Statement.Compare == EWorldBuilderCompare::AtLeast && Statement.Number == 0)
		{
			Problems.Add({Statement.bIsNegated ? LOCTEXT("NeverTrue", "\"At least 0\" is always true, so the opposite is never true.")
			                                   : LOCTEXT("AlwaysTrue", "\"At least 0\" is always true."), bAdvice});
		}
	}

	/** A condition on a variable that keeps the value it starts with. */
	void CheckVariableCondition(const FWorldBuilderMission& Mission, const FWorldBuilderTriggerIndex& Index,
	                            const FWorldBuilderStatement& Condition, FProblems& Problems)
	{
		const FWorldBuilderVariable* const Variable = WorldBuilderVariables::Find(Mission.Variables, Condition.VariableId);
		const bool bIsChanged = Variable && Algo::AnyOf(std::initializer_list<EKind>{EKind::SetSwitchVariable, EKind::SetVariable, EKind::ChangeVariable},
		                                                [&Index, Variable](const EKind Action) { return not Index.FindCauses(Action, Variable->Id).IsEmpty(); });
		// What it is compared with can change too.
		if (not Variable || bIsChanged || not Condition.Numbers.IsEmpty())
		{
			return;
		}
		const bool bIsTrue = Condition.Kind == EKind::SwitchVariableIs ? (Variable->Start != 0) == (Condition.Switch == EWorldBuilderSwitch::On)
			                     : GetIsTrue(Condition, Variable->Start);
		if (bIsTrue == Condition.bIsNegated)
		{
			Problems.Add({LOCTEXT("StaysFalse", "No action changes this variable, so this is never true."), bAdvice});
		}
	}

	/** A variable only becomes yes when an action says so, and when it was no before. */
	bool GetCanBecome(const FWorldBuilderTriggerIndex& Index, const FWorldBuilderVariable& Variable, const EWorldBuilderSwitch Value)
	{
		const EWorldBuilderSwitch Other = Value == EWorldBuilderSwitch::On ? EWorldBuilderSwitch::Off : EWorldBuilderSwitch::On;
		const bool bStartsSo = (Variable.Start != 0) == (Value == EWorldBuilderSwitch::On);
		return Index.GetSetsSwitch(Variable.Id, Value) && (not bStartsSo || Index.GetSetsSwitch(Variable.Id, Other));
	}

	/** @return Whether another trigger turns this one on later, and the variable can have the right value by itself then. */
	bool GetHappensWhenTurnedOn(const FWorldBuilderTriggerIndex& Index, const FWorldBuilderTrigger& Waiting,
	                            const FWorldBuilderStatement& Event, const FWorldBuilderVariable& Variable)
	{
		if (Waiting.bIsInitiallyOn || Index.FindCauses(EKind::TurnTriggerOn, Waiting.Id).IsEmpty())
		{
			return false;
		}
		const bool bIsSwitch = Event.Kind == EKind::SwitchVariableChanges;
		return bIsSwitch ? (Variable.Start != 0) == (Event.Switch == EWorldBuilderSwitch::On)
			: not Event.Numbers.IsEmpty() || GetIsTrue(Event, Variable.Start);
	}

	void CheckVariableEvent(const FWorldBuilderMission& Mission, const FWorldBuilderTriggerIndex& Index, const FWorldBuilderTrigger& Waiting,
	                        const FWorldBuilderStatement& Event, const FWorldBuilderStatementPlace& Place, FProblems& Problems)
	{
		const FWorldBuilderVariable* const Variable = WorldBuilderVariables::Find(Mission.Variables, Event.VariableId);
		if (not Variable)
		{
			return;
		}
		if (GetHappensWhenTurnedOn(Index, Waiting, Event, *Variable))
		{
			return;
		}
		const std::initializer_list<EKind> Changes = {EKind::SetSwitchVariable, EKind::SetVariable, EKind::ChangeVariable};
		// What it is compared with can change too.
		const bool bGoalChanges = Algo::AnyOf(Event.Numbers, [&](const FWorldBuilderNumberStep& Step)
		{
			return Step.Source.Kind != EKind::NumberInVariable || GetIsBrought(Index, Waiting, Place, Changes, Step.Source.VariableId);
		});
		if (not bGoalChanges && not GetIsBrought(Index, Waiting, Place, Changes, Variable->Id))
		{
			Problems.Add({LOCTEXT("NeverChanged", "No other action changes this variable."), bAdvice});
		}
		else if (Event.Kind == EKind::SwitchVariableChanges && not GetCanBecome(Index, *Variable, Event.Switch))
		{
			Problems.Add({LOCTEXT("NeverBecomes", "No action changes this variable to that."), bAdvice});
		}
		else if (Event.Kind == EKind::VariableReaches && Event.Numbers.IsEmpty() && GetIsTrue(Event, Variable->Start))
		{
			Problems.Add({
				LOCTEXT("TrueAtStart", "True from the start of the match, so it only happens after the variable has had another number."),
				bAdvice
			});
		}
	}
}

TArray<FWorldBuilderLineProblem> WorldBuilderLineCheck::Find(const FWorldBuilderMission& Mission, const FWorldBuilderTriggerIndex& Index,
                                                             const FWorldBuilderTrigger& Trigger, const FWorldBuilderStatementPlace& Place)
{
	using namespace WorldBuilderLineCheckPrivate;
	const TArray<FWorldBuilderStatement>& Statements = Trigger.GetStatements(Place.Role, Place.Part);
	const FWorldBuilderStatement& Statement = Statements[Place.Index];
	FProblems Problems;
	if (WorldBuilderBlocks::GetIsOpener(Statement.Kind))
	{
		CheckBlock(Statements, Place.Index, Problems);
	}
	if (Statement.Kind == EKind::VariableReaches || Statement.Kind == EKind::SwitchVariableChanges)
	{
		CheckVariableEvent(Mission, Index, Trigger, Statement, Place, Problems);
	}
	if (Statement.Kind == EKind::VariableIs || Statement.Kind == EKind::SwitchVariableIs)
	{
		CheckVariableCondition(Mission, Index, Statement, Problems);
	}
	CheckFlow(Trigger, Statement, Place, Problems);
	CheckTimer(Index, Trigger, Statement, Place, Problems);
	CheckUndo(Index, Statement, Problems);
	CheckUnmark(Trigger, Statement, Problems);
	CheckValues(Mission, Statement, Problems);
	WorldBuilderEventValues::ForEachIn(Statement, [&](const int32 Key, const bool bIsPlace)
	{
		CheckValue(Mission, Index, Trigger, Place, Key, bIsPlace, Problems);
	});
	CheckGone(Trigger, Statement, Problems);
	return Problems;
}

#undef LOCTEXT_NAMESPACE
