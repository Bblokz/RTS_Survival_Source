// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderObjectiveTrigger.h"

#include "Algo/AnyOf.h"
#include "WorldBuilderBlocks.h"
#include "WorldBuilderMission.h"
#include "WorldBuilderObjectiveTexts.h"
#include "WorldBuilderStatementTable.h"
#include "WorldBuilderTextCut.h"
#include "WorldBuilderVariableText.h"

#define LOCTEXT_NAMESPACE "WorldBuilderObjectiveTrigger"

namespace WorldBuilderObjectiveTriggersPrivate
{
	using EKind = EWorldBuilderStatementKind;
	using EPart = EWorldBuilderTriggerPart;
	using ERole = EWorldBuilderStatementRole;

	/** @return What the first action of this kind says, or nothing. One in an If/Then/Else is only known in the match. */
	FString FindText(const FWorldBuilderTrigger& Trigger, const EKind Kind)
	{
		for (int32 Line = 0; Line < Trigger.Actions.Num(); ++Line)
		{
			const FWorldBuilderStatement& Action = Trigger.Actions[Line];
			const bool bHasText = Action.Kind == Kind && not Action.Text.TrimStartAndEnd().IsEmpty();
			if (bHasText && WorldBuilderBlocks::GetIsSure(Trigger.Actions, Line))
			{
				return Action.Text;
			}
		}
		return FString();
	}

	/** @return Whether the actions of a part are sure to complete the objective, or to let it fail. */
	bool GetIsDecided(const FWorldBuilderTrigger& Trigger, const EPart Part)
	{
		const EKind Deciding = WorldBuilderObjectiveTriggers::GetDecidingAction(Part);
		const TArray<FWorldBuilderStatement>& Actions = Trigger.GetStatements(ERole::Action, Part);
		for (int32 Line = 0; Line < Actions.Num(); ++Line)
		{
			if (Actions[Line].Kind == Deciding && WorldBuilderBlocks::GetIsSure(Actions, Line))
			{
				return true;
			}
		}
		return false;
	}

	bool GetIsAction(const EKind Kind)
	{
		return WorldBuilderStatements::Get(Kind).Role == ERole::Action;
	}

	bool GetIsAllowedAction(const EPart Part, const EKind Kind)
	{
		switch (Kind)
		{
		case EKind::CompleteThisObjective: return Part == EPart::Complete;
		case EKind::FailThisObjective: return Part == EPart::Fail;
		default: return true;
		}
	}

	/** @return Whether the objective exists and is one that a trigger decides. */
	bool GetCanDecide(const FWorldBuilderMission& Mission, const int32 Objective)
	{
		return Mission.Objectives.IsValidIndex(Objective)
			&& Mission.Objectives[Objective].Kind == EWorldBuilderObjectiveKind::ByTrigger;
	}

	void KeepTriggerRight(FWorldBuilderTrigger& Trigger)
	{
		if (not Trigger.bIsForObjective)
		{
			Trigger.Objective = INDEX_NONE;
			Trigger.Complete = FWorldBuilderTriggerBranch();
			Trigger.Fail = FWorldBuilderTriggerBranch();
		}
		for (const FWorldBuilderStatementList& List : FWorldBuilderTrigger::GetLists())
		{
			Trigger.GetStatements(List.Role, List.Part).RemoveAll([&Trigger, &List](const FWorldBuilderStatement& Each)
			{
				// A condition among the actions belongs to an If/Then/Else, which asks it once.
				const bool bIsAsked = List.Role == ERole::Action && not GetIsAction(Each.Kind);
				return not bIsAsked && not WorldBuilderObjectiveTriggers::GetIsAllowed(Trigger, List.Part, Each.Kind);
			});
		}
		for (FWorldBuilderStatement& Event : Trigger.Events)
		{
			// An event cannot wait for what sets it off.
			Event.TargetKey = Event.TargetKey >= WorldBuilderFields::Cause ? INDEX_NONE : Event.TargetKey;
		}
		for (FWorldBuilderStatement& Condition : Trigger.Conditions)
		{
			// The start of an objective only waits for something that comes and stays.
			Condition.bIsNegated &= not Trigger.bIsForObjective;
		}
	}
}

bool WorldBuilderObjectiveTriggers::GetIsSpecial(const EWorldBuilderStatementKind Kind)
{
	switch (Kind)
	{
	case EWorldBuilderStatementKind::CompleteThisObjective:
	case EWorldBuilderStatementKind::FailThisObjective:
	case EWorldBuilderStatementKind::SetThisTitle:
	case EWorldBuilderStatementKind::SetThisDescription:
		return true;
	default:
		return false;
	}
}

bool WorldBuilderObjectiveTriggers::GetIsAllowed(const FWorldBuilderTrigger& Trigger, const EWorldBuilderTriggerPart Part,
                                                 const EWorldBuilderStatementKind Kind)
{
	using namespace WorldBuilderObjectiveTriggersPrivate;
	if (not Trigger.bIsForObjective)
	{
		return Part == EPart::Main && not GetIsSpecial(Kind);
	}
	if (GetIsAction(Kind))
	{
		return GetIsAllowedAction(Part, Kind);
	}
	const bool bIsCondition = WorldBuilderStatements::Get(Kind).Role == ERole::Condition;
	// Such a trigger has no events.
	const bool bIsAboutEvent = Kind == EKind::EventWas;
	return bIsCondition && not bIsAboutEvent && (Part != EPart::Main || Kind == EKind::TimeIsAfter || Kind == EKind::ObjectiveIsDone);
}

EWorldBuilderStatementKind WorldBuilderObjectiveTriggers::GetDecidingAction(const EWorldBuilderTriggerPart Part)
{
	return Part == EWorldBuilderTriggerPart::Fail ? EWorldBuilderStatementKind::FailThisObjective
	                                              : EWorldBuilderStatementKind::CompleteThisObjective;
}

bool WorldBuilderObjectiveTriggers::GetIsReady(const FWorldBuilderTrigger& Trigger, const EWorldBuilderTriggerPart Part)
{
	using namespace WorldBuilderObjectiveTriggersPrivate;
	if (not Trigger.bIsForObjective || Part == EPart::Main)
	{
		return false;
	}
	return Algo::AnyOf(Trigger.GetStatements(ERole::Condition, Part), &FWorldBuilderStatement::bIsEnabled)
		&& GetIsDecided(Trigger, Part);
}

bool WorldBuilderObjectiveTriggers::GetStartsItself(const TArray<FWorldBuilderTrigger>& Triggers, const FWorldBuilderTrigger& Trigger)
{
	const bool bHasConditions = Algo::AnyOf(Trigger.Conditions, &FWorldBuilderStatement::bIsEnabled);
	return bHasConditions || not Algo::AnyOf(Triggers, [&Trigger](const FWorldBuilderTrigger& Other)
	{
		return Other.Id != Trigger.Id
			&& Other.GetHasAction(EWorldBuilderStatementKind::StartObjective, EWorldBuilderField::Objective, Trigger.Objective);
	});
}

int32 WorldBuilderObjectiveTriggers::FindIndexFor(const FWorldBuilderMission& Mission, const int32 Objective)
{
	if (not WorldBuilderObjectiveTriggersPrivate::GetCanDecide(Mission, Objective))
	{
		return INDEX_NONE;
	}
	return Mission.Triggers.IndexOfByPredicate([Objective](const FWorldBuilderTrigger& Trigger)
	{
		return Trigger.bIsForObjective && Trigger.Objective == Objective;
	});
}

const FWorldBuilderTrigger* WorldBuilderObjectiveTriggers::FindFor(const FWorldBuilderMission& Mission, const int32 Objective)
{
	const int32 Index = FindIndexFor(Mission, Objective);
	return Index == INDEX_NONE ? nullptr : &Mission.Triggers[Index];
}

bool WorldBuilderObjectiveTriggers::GetLacksTrigger(const FWorldBuilderMission& Mission, const int32 Objective)
{
	return Mission.Objectives.IsValidIndex(Objective) && Mission.Objectives[Objective].Kind == EWorldBuilderObjectiveKind::ByTrigger
		&& FindIndexFor(Mission, Objective) == INDEX_NONE;
}

FString WorldBuilderObjectiveTriggers::GetFirstDescription()
{
	return LOCTEXT("FirstDescription", "Description").ToString();
}

bool WorldBuilderObjectiveTriggers::GetHasFailPart(const FWorldBuilderTrigger& Trigger)
{
	const bool bDoesMore = Algo::AnyOf(Trigger.Fail.Actions, [](const FWorldBuilderStatement& Action)
	{
		return Action.bIsEnabled && Action.Kind != EWorldBuilderStatementKind::FailThisObjective;
	});
	return bDoesMore || Algo::AnyOf(Trigger.Fail.Conditions, &FWorldBuilderStatement::bIsEnabled);
}

FWorldBuilderTrigger WorldBuilderObjectiveTriggers::Make(const FWorldBuilderMission& Mission, const int32 Objective)
{
	FWorldBuilderTrigger Trigger;
	Trigger.bIsForObjective = true;
	Trigger.Objective = Objective;
	const FString Title = WorldBuilderObjectiveTexts::GetTitle(Mission, Objective).ToString();
	Trigger.Name = WorldBuilderTextCut::Left(Title, WorldBuilderTriggerLimits::MaxNameLength);
	FWorldBuilderStatement SetTitle = WorldBuilderStatements::Make(EWorldBuilderStatementKind::SetThisTitle);
	SetTitle.Text = Title;
	Trigger.Actions = {SetTitle};
	FWorldBuilderStatement& SetDescription = Trigger.Actions.Add_GetRef(
		WorldBuilderStatements::Make(EWorldBuilderStatementKind::SetThisDescription));
	const FString Description = GetDescription(Mission, Objective);
	SetDescription.Text = Description.TrimStartAndEnd().IsEmpty() ? GetFirstDescription() : Description;
	Trigger.Fail.Actions = {WorldBuilderStatements::Make(EWorldBuilderStatementKind::FailThisObjective)};
	Trigger.Complete.Actions = {WorldBuilderStatements::Make(EWorldBuilderStatementKind::CompleteThisObjective)};
	return Trigger;
}

namespace WorldBuilderObjectiveTriggersPrivate
{
	/** @return Place of an objective that still needs a trigger, or INDEX_NONE. */
	int32 FindWithoutTrigger(const FWorldBuilderMission& Mission)
	{
		for (int32 Index = 0; Index < Mission.Objectives.Num(); ++Index)
		{
			const bool bIsByTrigger = Mission.Objectives[Index].Kind == EWorldBuilderObjectiveKind::ByTrigger;
			if (bIsByTrigger && WorldBuilderObjectiveTriggers::FindFor(Mission, Index) == nullptr)
			{
				return Index;
			}
		}
		return INDEX_NONE;
	}
}

bool WorldBuilderObjectiveTriggers::GetHasFreeObjective(const FWorldBuilderMission& Mission)
{
	return Mission.Objectives.Num() < WorldBuilderMissionLimits::MaxObjectives
		|| WorldBuilderObjectiveTriggersPrivate::FindWithoutTrigger(Mission) != INDEX_NONE;
}

int32 WorldBuilderObjectiveTriggers::TakeFreeObjective(FWorldBuilderMission& Mission)
{
	const int32 Free = WorldBuilderObjectiveTriggersPrivate::FindWithoutTrigger(Mission);
	if (Free != INDEX_NONE)
	{
		return Free;
	}
	if (Mission.Objectives.Num() >= WorldBuilderMissionLimits::MaxObjectives)
	{
		return INDEX_NONE;
	}
	constexpr EWorldBuilderObjectiveKind Kind = EWorldBuilderObjectiveKind::ByTrigger;
	const FString Title = WorldBuilderObjectiveTexts::MakeFreeTitle(Mission, Kind, Mission.Objectives.Num() + 1);
	FWorldBuilderObjective& Added = Mission.Objectives.AddDefaulted_GetRef();
	Added.Kind = Kind;
	Added.Title = Title;
	return Mission.Objectives.Num() - 1;
}

FString WorldBuilderObjectiveTriggers::GetTitle(const FWorldBuilderMission& Mission, const int32 Objective)
{
	if (not Mission.Objectives.IsValidIndex(Objective))
	{
		return FString();
	}
	const FWorldBuilderTrigger* const Trigger = FindFor(Mission, Objective);
	const FString Title = Trigger ? WorldBuilderObjectiveTriggersPrivate::FindText(*Trigger, EWorldBuilderStatementKind::SetThisTitle)
	                              : FString();
	return Title.IsEmpty() ? Mission.Objectives[Objective].Title : WorldBuilderVariableTexts::FillStart(Title, Mission.Variables);
}

FString WorldBuilderObjectiveTriggers::GetDescription(const FWorldBuilderMission& Mission, const int32 Objective)
{
	if (const FWorldBuilderTrigger* const Trigger = FindFor(Mission, Objective))
	{
		const FString Text = WorldBuilderObjectiveTriggersPrivate::FindText(*Trigger, EWorldBuilderStatementKind::SetThisDescription);
		return WorldBuilderVariableTexts::FillStart(Text, Mission.Variables);
	}
	return Mission.Objectives.IsValidIndex(Objective) ? Mission.Objectives[Objective].Description : FString();
}

FWorldBuilderStatement WorldBuilderObjectiveTriggers::Resolve(const FWorldBuilderTrigger& Trigger, const FWorldBuilderStatement& Statement)
{
	using EKind = EWorldBuilderStatementKind;
	if (not GetIsSpecial(Statement.Kind))
	{
		return Statement;
	}
	FWorldBuilderStatement Ordinary = Statement;
	Ordinary.Objective = Trigger.Objective;
	switch (Statement.Kind)
	{
	case EKind::CompleteThisObjective:
		Ordinary.Kind = EKind::CompleteObjective;
		break;
	case EKind::FailThisObjective:
		Ordinary.Kind = EKind::FailObjective;
		break;
	case EKind::SetThisTitle:
		Ordinary.Kind = EKind::SetObjectiveTitle;
		break;
	default:
		Ordinary.Kind = EKind::SetObjectiveDescription;
		break;
	}
	return Ordinary;
}

void WorldBuilderObjectiveTriggers::KeepRight(FWorldBuilderMission& Mission)
{
	TSet<int32> Decided;
	for (FWorldBuilderTrigger& Trigger : Mission.Triggers)
	{
		WorldBuilderObjectiveTriggersPrivate::KeepTriggerRight(Trigger);
		const bool bIsFree = WorldBuilderObjectiveTriggersPrivate::GetCanDecide(Mission, Trigger.Objective)
			&& not Decided.Contains(Trigger.Objective);
		Trigger.Objective = bIsFree ? Trigger.Objective : INDEX_NONE;
		Decided.Add(Trigger.Objective);
	}
}

#undef LOCTEXT_NAMESPACE
