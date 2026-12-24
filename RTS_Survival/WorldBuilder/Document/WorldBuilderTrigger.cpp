// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderTrigger.h"

#include "Algo/AnyOf.h"
#include "WorldBuilderBlocks.h"
#include "WorldBuilderMission.h"
#include "WorldBuilderObjectiveTrigger.h"
#include "WorldBuilderStatementTable.h"
#include "WorldBuilderVariableText.h"

namespace WorldBuilderTriggersPrivate
{
	using EKind = EWorldBuilderStatementKind;
	using EField = EWorldBuilderField;
	using EPart = EWorldBuilderTriggerPart;
	using ERole = EWorldBuilderStatementRole;

	constexpr FWorldBuilderStatementList Lists[] = {
		{EPart::Main, ERole::Event}, {EPart::Main, ERole::Condition}, {EPart::Main, ERole::Action},
		{EPart::Complete, ERole::Condition}, {EPart::Complete, ERole::Action},
		{EPart::Fail, ERole::Condition}, {EPart::Fail, ERole::Action}
	};

	constexpr EPart Parts[] = {EPart::Main, EPart::Complete, EPart::Fail};

	/** Whether one of the possible triggers has this action for this key. */
	bool GetIsCausedBy(const FWorldBuilderMission& Mission, const TArray<bool>& Possible, const EKind Action, const EField Field,
	                   const int32 Key)
	{
		for (int32 Index = 0; Index < Mission.Triggers.Num(); ++Index)
		{
			const bool bCauses = Algo::AnyOf(Parts, [&](const EPart Part)
			{
				return WorldBuilderTriggers::GetIsPartPossible(Mission, Possible, Index, Part)
					&& Mission.Triggers[Index].GetHasActionIn(Part, Action, Field, Key);
			});
			if (bCauses)
			{
				return true;
			}
		}
		return false;
	}

	/** @return Whether a force that triggers hold back is sent by one that can happen; others need nobody. */
	bool GetCanForceCome(const FWorldBuilderMission& Mission, const TArray<bool>& Possible, const int32 GroupKey)
	{
		return not WorldBuilderTriggers::GetIsForceHeld(Mission, GroupKey)
			|| GetIsCausedBy(Mission, Possible, EKind::SendForce, EField::Force, GroupKey);
	}

	bool GetCanObjectiveEnd(const FWorldBuilderMission& Mission, const TArray<bool>& Possible, const int32 Objective, const bool bIsDone)
	{
		if (not Mission.Objectives.IsValidIndex(Objective))
		{
			return false;
		}
		const EKind Action = bIsDone ? EKind::CompleteObjective : EKind::FailObjective;
		if (GetIsCausedBy(Mission, Possible, Action, EField::Objective, Objective))
		{
			return true;
		}
		const FWorldBuilderObjective& Goal = Mission.Objectives[Objective];
		if (Goal.Kind == EWorldBuilderObjectiveKind::ByTrigger)
		{
			const int32 Decider = WorldBuilderObjectiveTriggers::FindIndexFor(Mission, Objective);
			return Decider != INDEX_NONE
				&& WorldBuilderTriggers::GetIsPartPossible(Mission, Possible, Decider, bIsDone ? EPart::Complete : EPart::Fail);
		}
		// Buildings to protect without a time are only safe when the match is over, and only they can be lost.
		const bool bCanEnd = bIsDone ? Goal.GetCanBeDone() : Goal.Kind == EWorldBuilderObjectiveKind::Protect;
		return bCanEnd && WorldBuilderTriggers::GetCanObjectiveStart(Mission, Possible, Objective);
	}

	bool GetIsTriggerPossible(const FWorldBuilderMission& Mission, const TArray<bool>& Possible, const int32 Id)
	{
		const int32 Index = Mission.Triggers.IndexOfByPredicate([Id](const FWorldBuilderTrigger& Trigger) { return Trigger.Id == Id; });
		return Possible.IsValidIndex(Index) && Possible[Index];
	}

	bool GetCanConditionsHold(const FWorldBuilderMission& Mission, const TArray<bool>& Possible, const FWorldBuilderTrigger& Trigger,
	                          const EPart Part = EPart::Main)
	{
		int32 Asked = 0;
		int32 Held = 0;
		for (const FWorldBuilderStatement& Condition : Trigger.GetStatements(ERole::Condition, Part))
		{
			if (Condition.bIsEnabled)
			{
				++Asked;
				Held += WorldBuilderTriggers::GetIsPossible(Mission, Possible, Condition) ? 1 : 0;
			}
		}
		return Asked == 0 || (Trigger.GetNeedsAll(Part) ? Held == Asked : Held > 0);
	}

	/** @return Whether the objective that the trigger decides can start. */
	bool GetCanStartOwnObjective(const FWorldBuilderMission& Mission, const TArray<bool>& Possible, const FWorldBuilderTrigger& Trigger)
	{
		if (Trigger.Objective == INDEX_NONE)
		{
			return false;
		}
		const bool bStartsItself = WorldBuilderObjectiveTriggers::GetStartsItself(Mission.Triggers, Trigger)
			&& GetCanConditionsHold(Mission, Possible, Trigger);
		return bStartsItself || GetIsCausedBy(Mission, Possible, EKind::StartObjective, EField::Objective, Trigger.Objective);
	}

	bool GetCanHappen(const FWorldBuilderMission& Mission, const TArray<bool>& Possible, const FWorldBuilderTrigger& Trigger)
	{
		if (not Trigger.bIsEnabled)
		{
			return false;
		}
		const bool bIsOn = Trigger.bIsInitiallyOn
			|| GetIsCausedBy(Mission, Possible, EKind::TurnTriggerOn, EField::Trigger, Trigger.Id);
		if (Trigger.bIsForObjective)
		{
			return bIsOn && GetCanStartOwnObjective(Mission, Possible, Trigger);
		}
		const bool bHasEvent = Algo::AnyOf(Trigger.Events, [&](const FWorldBuilderStatement& Event)
		{
			return Event.bIsEnabled && WorldBuilderTriggers::GetIsPossible(Mission, Possible, Event);
		});
		const bool bIsCalled = GetIsCausedBy(Mission, Possible, EKind::RunTrigger, EField::Trigger, Trigger.Id);
		// A trigger that is off ignores its events, but others can still run it.
		return ((bIsOn && bHasEvent) || bIsCalled) && GetCanConditionsHold(Mission, Possible, Trigger);
	}

	/** @return Whether a statement has something that older games do not know. */
	bool GetIsNew(const FWorldBuilderStatement& Statement)
	{
		bool bIsNew = Statement.Kind >= EKind::VariableReaches || not WorldBuilderVariableTexts::ListIds(Statement.Text).IsEmpty();
		const FWorldBuilderStatement& Usual = WorldBuilderStatements::Get(Statement.Kind).Default;
		for (const FWorldBuilderFieldInfo& Info : WorldBuilderStatements::Get(Statement.Kind).Fields)
		{
			bIsNew |= WorldBuilderFields::GetIsCause(Info.Field, Statement.GetKey(Info.Field));
			bIsNew |= Info.Field == EField::Compare && Statement.Compare == EWorldBuilderCompare::Exactly;
			bIsNew |= Info.Field == EField::Line && Statement.Line >= EWorldBuilderTriggerLine::NewBuilding;
			bIsNew |= Info.bIsLater && Statement.GetChoice(Info.Field) != Usual.GetChoice(Info.Field);
		}
		return bIsNew;
	}

	/** @return Whether a statement came with version 7 of the file. */
	bool GetIsOfFilmGame(const FWorldBuilderStatement& Statement)
	{
		const bool bIsNewStrike = Statement.Kind == EKind::CallStrike && Statement.Strike >= EWorldBuilderStrike::Minefield;
		return bIsNewStrike || Statement.Kind >= EKind::FlyCamera;
	}

	/** @param Index Place of the trigger in the list. @return Whether one of the two ends of an objective can come. */
	bool GetCanBranchHappen(const FWorldBuilderMission& Mission, const TArray<bool>& Possible, const int32 Index, const EPart Part)
	{
		const FWorldBuilderTrigger& Trigger = Mission.Triggers[Index];
		return Trigger.bIsForObjective && Possible[Index] && WorldBuilderObjectiveTriggers::GetIsReady(Trigger, Part)
			&& GetCanConditionsHold(Mission, Possible, Trigger, Part);
	}
}

bool FWorldBuilderTriggerFolder::operator==(const FWorldBuilderTriggerFolder& Other) const
{
	// The engine compares strings without looking at capitals.
	return Id == Other.Id && Name.Equals(Other.Name, ESearchCase::CaseSensitive);
}

TConstArrayView<FWorldBuilderStatementList> FWorldBuilderTrigger::GetLists()
{
	return WorldBuilderTriggersPrivate::Lists;
}

TArray<FWorldBuilderStatement>& FWorldBuilderTrigger::GetStatements(const EWorldBuilderStatementRole Role,
                                                                    const EWorldBuilderTriggerPart Part)
{
	if (Role == EWorldBuilderStatementRole::Event)
	{
		return Events;
	}
	const bool bIsAction = Role == EWorldBuilderStatementRole::Action;
	switch (Part)
	{
	case EWorldBuilderTriggerPart::Complete: return bIsAction ? Complete.Actions : Complete.Conditions;
	case EWorldBuilderTriggerPart::Fail: return bIsAction ? Fail.Actions : Fail.Conditions;
	default: return bIsAction ? Actions : Conditions;
	}
}

const TArray<FWorldBuilderStatement>& FWorldBuilderTrigger::GetStatements(const EWorldBuilderStatementRole Role,
                                                                          const EWorldBuilderTriggerPart Part) const
{
	return const_cast<FWorldBuilderTrigger*>(this)->GetStatements(Role, Part);
}

bool FWorldBuilderTrigger::GetNeedsAll(const EWorldBuilderTriggerPart Part) const
{
	switch (Part)
	{
	case EWorldBuilderTriggerPart::Complete: return Complete.bNeedsAllConditions;
	case EWorldBuilderTriggerPart::Fail: return Fail.bNeedsAllConditions;
	default: return bNeedsAllConditions;
	}
}

void FWorldBuilderTrigger::SetNeedsAll(const EWorldBuilderTriggerPart Part, const bool bNeedsAll)
{
	switch (Part)
	{
	case EWorldBuilderTriggerPart::Complete:
		Complete.bNeedsAllConditions = bNeedsAll;
		break;
	case EWorldBuilderTriggerPart::Fail:
		Fail.bNeedsAllConditions = bNeedsAll;
		break;
	default:
		bNeedsAllConditions = bNeedsAll;
		break;
	}
}

void FWorldBuilderTrigger::ForEachStatement(const TFunctionRef<void(FWorldBuilderStatement&)> Visitor)
{
	for (const FWorldBuilderStatementList& List : GetLists())
	{
		for (FWorldBuilderStatement& Statement : GetStatements(List.Role, List.Part))
		{
			Visitor(Statement);
		}
	}
}

bool FWorldBuilderTrigger::GetHasAction(const EWorldBuilderStatementKind Kind, const EWorldBuilderField Field, const int32 Key) const
{
	return Algo::AnyOf(WorldBuilderTriggersPrivate::Parts, [&](const EWorldBuilderTriggerPart Part)
	{
		return GetHasActionIn(Part, Kind, Field, Key);
	});
}

bool FWorldBuilderTrigger::GetHasActionIn(const EWorldBuilderTriggerPart Part, const EWorldBuilderStatementKind Kind,
                                          const EWorldBuilderField Field, const int32 Key) const
{
	const TArray<FWorldBuilderStatement>& Listed = GetStatements(EWorldBuilderStatementRole::Action, Part);
	for (int32 Index = 0; bIsEnabled && Key != INDEX_NONE && Index < Listed.Num(); ++Index)
	{
		const bool bIsNamed = Listed[Index].Kind == Kind && Listed[Index].GetKey(Field) == Key;
		if (bIsNamed && WorldBuilderBlocks::GetIsLive(Listed, Index))
		{
			return true;
		}
	}
	return false;
}

int32 FWorldBuilderTrigger::GetActionNumber(const EWorldBuilderTriggerPart Part, const int32 Index)
{
	return static_cast<int32>(Part) * WorldBuilderTriggerLimits::MaxActions + Index;
}

const FWorldBuilderStatement* FWorldBuilderTrigger::FindAction(const int32 Number) const
{
	const int32 Part = Number / WorldBuilderTriggerLimits::MaxActions;
	if (Number < 0 || Part >= static_cast<int32>(EWorldBuilderTriggerPart::Count))
	{
		return nullptr;
	}
	const TArray<FWorldBuilderStatement>& Listed = GetStatements(EWorldBuilderStatementRole::Action, static_cast<EWorldBuilderTriggerPart>(Part));
	const int32 Index = Number % WorldBuilderTriggerLimits::MaxActions;
	return Listed.IsValidIndex(Index) ? &Listed[Index] : nullptr;
}

bool FWorldBuilderTrigger::GetNames(const EWorldBuilderField Field, const int32 Key) const
{
	const auto GetIsNamed = [Field, Key](const FWorldBuilderStatement& Statement)
	{
		return Statement.GetKey(Field) == Key;
	};
	const bool bDecides = bIsForObjective && Field == EWorldBuilderField::Objective && Objective == Key;
	return Key != INDEX_NONE && (bDecides || Algo::AnyOf(GetLists(), [&](const FWorldBuilderStatementList& List)
	{
		return Algo::AnyOf(GetStatements(List.Role, List.Part), GetIsNamed);
	}));
}

bool FWorldBuilderTrigger::operator==(const FWorldBuilderTrigger& Other) const
{
	// The engine compares strings without looking at capitals.
	return Id == Other.Id && FolderId == Other.FolderId && bIsEnabled == Other.bIsEnabled && bIsInitiallyOn == Other.bIsInitiallyOn
		&& bRepeats == Other.bRepeats && PauseSeconds == Other.PauseSeconds && bNeedsAllConditions == Other.bNeedsAllConditions
		&& Events == Other.Events && Conditions == Other.Conditions && Actions == Other.Actions
		&& bIsForObjective == Other.bIsForObjective && Objective == Other.Objective && Complete == Other.Complete && Fail == Other.Fail
		&& Name.Equals(Other.Name, ESearchCase::CaseSensitive) && Comment.Equals(Other.Comment, ESearchCase::CaseSensitive);
}

int32 FWorldBuilderTrigger::GetLimit(const EWorldBuilderStatementRole Role)
{
	switch (Role)
	{
	case EWorldBuilderStatementRole::Event: return WorldBuilderTriggerLimits::MaxEvents;
	case EWorldBuilderStatementRole::Condition: return WorldBuilderTriggerLimits::MaxConditions;
	default: return WorldBuilderTriggerLimits::MaxActions;
	}
}

bool WorldBuilderTriggers::GetIsForceHeld(const FWorldBuilderMission& Mission, const int32 GroupKey)
{
	return Mission.Triggers.ContainsByPredicate([GroupKey](const FWorldBuilderTrigger& Trigger)
	{
		return Trigger.GetHasAction(EWorldBuilderStatementKind::SendForce, EWorldBuilderField::Force, GroupKey);
	});
}

bool WorldBuilderTriggers::GetStandsAtStart(const FWorldBuilderMission& Mission, const FWorldBuilderGroup& Group)
{
	return Group.GetCanBeTarget() && not GetIsForceHeld(Mission, Group.Key);
}

bool WorldBuilderTriggers::GetIsObjectiveHeld(const FWorldBuilderMission& Mission, const int32 Objective)
{
	const FWorldBuilderTrigger* const Decider = WorldBuilderObjectiveTriggers::FindFor(Mission, Objective);
	if (Decider && Decider->bIsEnabled)
	{
		// Its trigger starts it, at the earliest with the first look at the triggers.
		return true;
	}
	return Mission.Triggers.ContainsByPredicate([Objective](const FWorldBuilderTrigger& Trigger)
	{
		return Trigger.GetHasAction(EWorldBuilderStatementKind::StartObjective, EWorldBuilderField::Objective, Objective);
	});
}

bool WorldBuilderTriggers::GetCanObjectiveStart(const FWorldBuilderMission& Mission, const TArray<bool>& Possible,
                                                const int32 Objective)
{
	const int32 Decider = WorldBuilderObjectiveTriggers::FindIndexFor(Mission, Objective);
	const bool bIsStarted = Decider != INDEX_NONE && Possible[Decider];
	return bIsStarted || not GetIsObjectiveHeld(Mission, Objective) || WorldBuilderTriggersPrivate::GetIsCausedBy(
		Mission, Possible, EWorldBuilderStatementKind::StartObjective, EWorldBuilderField::Objective, Objective);
}

bool WorldBuilderTriggers::GetIsPossible(const FWorldBuilderMission& Mission, const TArray<bool>& Possible,
                                         const FWorldBuilderStatement& Statement)
{
	using namespace WorldBuilderTriggersPrivate;
	if (not WorldBuilderStatements::GetIsComplete(Statement))
	{
		return false;
	}
	if (Statement.bIsNegated || Statement.TargetKey == WorldBuilderFields::Cause)
	{
		// What must not be true can always be so at some moment.
		return true;
	}
	switch (Statement.Kind)
	{
	case EKind::TargetDestroyed:
	case EKind::TargetIsAlive:
	case EKind::TargetIsDestroyed:
	case EKind::ForceArrived:
	case EKind::TargetWeakened:
	case EKind::TargetIsWeakened:
	case EKind::TargetFights:
	case EKind::TargetIsFighting:
		return GetCanForceCome(Mission, Possible, Statement.TargetKey);
	case EKind::ObjectiveCompleted:
	case EKind::ObjectiveIsDone:
		return GetCanObjectiveEnd(Mission, Possible, Statement.Objective, true);
	case EKind::ObjectiveFailed:
		return GetCanObjectiveEnd(Mission, Possible, Statement.Objective, false);
	case EKind::ObjectiveIsOpen:
		return GetCanObjectiveStart(Mission, Possible, Statement.Objective);
	case EKind::TriggerRan:
	case EKind::TriggerHasRun:
		return GetIsTriggerPossible(Mission, Possible, Statement.TriggerId);
	default:
		return true;
	}
}

bool WorldBuilderTriggers::GetIsPartPossible(const FWorldBuilderMission& Mission, const TArray<bool>& Possible, const int32 Trigger,
                                             const EWorldBuilderTriggerPart Part)
{
	const int32 Place = static_cast<int32>(Part) * Mission.Triggers.Num() + Trigger;
	return Possible.IsValidIndex(Place) && Possible[Place];
}

TArray<bool> WorldBuilderTriggers::ListPossible(const FWorldBuilderMission& Mission)
{
	using namespace WorldBuilderTriggersPrivate;
	const int32 Triggers = Mission.Triggers.Num();
	TArray<bool> Possible;
	Possible.Init(false, Triggers * UE_ARRAY_COUNT(Parts));
	// Every round finds at least one more, or nothing changes any longer.
	const int32 MostRounds = Possible.Num();
	for (int32 Round = 0; Round < MostRounds; ++Round)
	{
		const TArray<bool> Before = Possible;
		for (int32 Index = 0; Index < Triggers; ++Index)
		{
			Possible[Index] = GetCanHappen(Mission, Before, Mission.Triggers[Index]);
			Possible[Triggers + Index] = GetCanBranchHappen(Mission, Before, Index, EPart::Complete);
			Possible[Triggers * 2 + Index] = GetCanBranchHappen(Mission, Before, Index, EPart::Fail);
		}
		if (Possible == Before)
		{
			break;
		}
	}
	return Possible;
}

const FWorldBuilderTrigger* WorldBuilderTriggers::Find(const FWorldBuilderMission& Mission, const int32 Id)
{
	return Mission.Triggers.FindByPredicate([Id](const FWorldBuilderTrigger& Trigger) { return Trigger.Id == Id; });
}

int32 WorldBuilderTriggers::GetFreeId(const FWorldBuilderMission& Mission)
{
	int32 Id = 1;
	while (Find(Mission, Id))
	{
		++Id;
	}
	return Id;
}

int32 WorldBuilderTriggers::GetFreeFolderId(const FWorldBuilderMission& Mission)
{
	int32 Id = 1;
	while (Mission.TriggerFolders.ContainsByPredicate([Id](const FWorldBuilderTriggerFolder& Folder) { return Folder.Id == Id; }))
	{
		++Id;
	}
	return Id;
}

void WorldBuilderTriggers::ForEachKey(FWorldBuilderMission& Mission,
                                      const TFunctionRef<void(EWorldBuilderField Field, int32& Key)> Visitor)
{
	for (FWorldBuilderTrigger& Trigger : Mission.Triggers)
	{
		Trigger.ForEachStatement([&Visitor](FWorldBuilderStatement& Statement)
		{
			WorldBuilderStatements::ForEachKey(Statement, Visitor);
		});
		if (Trigger.bIsForObjective)
		{
			Visitor(EWorldBuilderField::Objective, Trigger.Objective);
		}
	}
}

void WorldBuilderTriggers::ForgetObjective(FWorldBuilderMission& Mission, const int32 Objective)
{
	ForEachKey(Mission, [Objective](const EWorldBuilderField Field, int32& Key)
	{
		if (Field != EWorldBuilderField::Objective)
		{
			return;
		}
		Key = Key == Objective ? INDEX_NONE : Key - (Key > Objective ? 1 : 0);
	});
}

bool WorldBuilderTriggers::GetNeedsNewGame(const FWorldBuilderMission& Mission)
{
	// Older games refuse a longer list as damaged.
	constexpr int32 MostActionsBefore = 30;
	return not Mission.Variables.IsEmpty() || Algo::AnyOf(Mission.Triggers, [](const FWorldBuilderTrigger& Trigger)
	{
		return Algo::AnyOf(FWorldBuilderTrigger::GetLists(), [&Trigger](const FWorldBuilderStatementList& List)
		{
			const TArray<FWorldBuilderStatement>& Listed = Trigger.GetStatements(List.Role, List.Part);
			return Listed.Num() > MostActionsBefore || Algo::AnyOf(Listed, WorldBuilderTriggersPrivate::GetIsNew);
		});
	});
}

bool WorldBuilderTriggers::GetNeedsNewestGame(const FWorldBuilderMission& Mission)
{
	return Algo::AnyOf(Mission.Triggers, [](const FWorldBuilderTrigger& Trigger)
	{
		return Algo::AnyOf(FWorldBuilderTrigger::GetLists(), [&Trigger](const FWorldBuilderStatementList& List)
		{
			return Algo::AnyOf(Trigger.GetStatements(List.Role, List.Part), [](const FWorldBuilderStatement& Statement)
			{
				const bool bIsFreezeStrike = Statement.Kind == EWorldBuilderStatementKind::CallStrike
					&& Statement.Strike == EWorldBuilderStrike::FreezeStrike;
				return bIsFreezeStrike || Statement.Kind >= EWorldBuilderStatementKind::PlayAmbience;
			});
		});
	});
}

bool WorldBuilderTriggers::GetNeedsFilmGame(const FWorldBuilderMission& Mission)
{
	// Older games refuse a longer list as damaged.
	constexpr int32 MostShotsBefore = 8;
	const bool bHasFlight = Mission.Shots.Num() > MostShotsBefore
		|| Algo::AnyOf(Mission.Shots, [](const FWorldBuilderShot& Shot) { return Shot.Flight != 0; });
	const bool bHasPatrolFromAir = Algo::AnyOf(Mission.Groups, [](const FWorldBuilderGroup& Group)
	{
		return Group.Type == EWorldBuilderGroupType::AirDrop && not Group.Route.IsEmpty();
	});
	return bHasFlight || bHasPatrolFromAir || Algo::AnyOf(Mission.Triggers, [](const FWorldBuilderTrigger& Trigger)
	{
		return Algo::AnyOf(FWorldBuilderTrigger::GetLists(), [&Trigger](const FWorldBuilderStatementList& List)
		{
			return Algo::AnyOf(Trigger.GetStatements(List.Role, List.Part), WorldBuilderTriggersPrivate::GetIsOfFilmGame);
		});
	});
}

void WorldBuilderTriggers::ForgetMissing(FWorldBuilderMission& Mission)
{
	const auto GetIsThere = [&Mission](const EWorldBuilderField Field, const int32 Key)
	{
		switch (Field)
		{
		case EWorldBuilderField::Region: return Mission.FindRegion(Key) != nullptr;
		case EWorldBuilderField::Place: return WorldBuilderFields::GetIsCause(Field, Key) || Mission.FindPoint(Key) != nullptr;
		case EWorldBuilderField::Objective: return Mission.Objectives.IsValidIndex(Key);
		case EWorldBuilderField::Trigger: return Find(Mission, Key) != nullptr;
		case EWorldBuilderField::Variable: return WorldBuilderVariables::Find(Mission.Variables, Key) != nullptr;
		// The document knows the objects; it looks for these itself.
		default: return true;
		}
	};
	ForEachKey(Mission, [&GetIsThere](const EWorldBuilderField Field, int32& Key)
	{
		Key = GetIsThere(Field, Key) ? Key : INDEX_NONE;
	});
	for (FWorldBuilderTrigger& Trigger : Mission.Triggers)
	{
		Trigger.ForEachStatement([&Mission](FWorldBuilderStatement& Statement)
		{
			WorldBuilderVariableTexts::ForgetMissing(Statement.Text, Mission.Variables);
		});
		const bool bHasFolder = Mission.TriggerFolders.ContainsByPredicate([&Trigger](const FWorldBuilderTriggerFolder& Folder)
		{
			return Folder.Id == Trigger.FolderId;
		});
		Trigger.FolderId = bHasFolder ? Trigger.FolderId : INDEX_NONE;
	}
}
