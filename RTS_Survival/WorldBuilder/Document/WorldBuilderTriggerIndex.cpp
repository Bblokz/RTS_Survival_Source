// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderTriggerIndex.h"

#include "Algo/AnyOf.h"
#include "WorldBuilderBlocks.h"
#include "WorldBuilderMission.h"

namespace WorldBuilderTriggerIndexPrivate
{
	using EKind = EWorldBuilderStatementKind;
	using EField = EWorldBuilderField;

	/** @return The field that says on what such an action acts, or nothing for an action that nobody asks about. */
	TOptional<EField> FindFieldOf(const EKind Action)
	{
		switch (Action)
		{
		case EKind::SendForce:
			return EField::Force;
		case EKind::RunTrigger:
		case EKind::TurnTriggerOn:
			return EField::Trigger;
		case EKind::StartObjective:
		case EKind::CompleteObjective:
		case EKind::FailObjective:
			return EField::Objective;
		case EKind::StartTimer:
		case EKind::ShowTimer:
			return EField::TimerVariable;
		case EKind::SetVariable:
		case EKind::ChangeVariable:
			return EField::Variable;
		case EKind::SetSwitchVariable:
			return EField::SwitchVariable;
		case EKind::SetTextVariable:
			return EField::TextVariable;
		case EKind::SetPointVariable:
			return EField::PointVariable;
		case EKind::SetUnitVariable:
			return EField::UnitVariable;
		case EKind::MarkTarget:
			return EField::Target;
		default:
			return {};
		}
	}

	/** @return FCause's key of an action, or INDEX_NONE for one that nobody asks about. */
	int32 FindKeyOf(const FWorldBuilderStatement& Action)
	{
		if (Action.Kind == EKind::ShowCountdown || Action.Kind == EKind::PlayMusic || Action.Kind == EKind::WinMatch)
		{
			return FWorldBuilderTriggerIndex::AnyKey;
		}
		const TOptional<EField> Field = FindFieldOf(Action.Kind);
		const int32 Key = Field ? Action.GetKey(Field.GetValue()) : INDEX_NONE;
		const bool bIsMarkOfMatch = Action.Kind == EKind::MarkTarget && WorldBuilderFields::GetIsOfMatch(EField::Target, Key);
		return bIsMarkOfMatch ? FWorldBuilderTriggerIndex::AnyKey : Key;
	}
}

FWorldBuilderTriggerIndex::FWorldBuilderTriggerIndex(const FWorldBuilderMission& Mission)
{
	for (int32 Place = 0; Place < Mission.Triggers.Num(); ++Place)
	{
		const FWorldBuilderTrigger& Trigger = Mission.Triggers[Place];
		M_Places.FindOrAdd(Trigger.Id, Place);
		const bool bDecides = Trigger.bIsForObjective && Mission.Objectives.IsValidIndex(Trigger.Objective)
			&& Mission.Objectives[Trigger.Objective].Kind == EWorldBuilderObjectiveKind::ByTrigger;
		if (bDecides)
		{
			M_Deciders.FindOrAdd(Trigger.Objective, Place);
		}
		for (const EWorldBuilderTriggerPart Part :
		     {EWorldBuilderTriggerPart::Main, EWorldBuilderTriggerPart::Complete, EWorldBuilderTriggerPart::Fail})
		{
			AddCauses(Trigger, Place, Part);
		}
		for (const FWorldBuilderStatement& Event : Trigger.Events)
		{
			if (Event.bIsEnabled && Event.Kind == EWorldBuilderStatementKind::TriggerRan)
			{
				M_Listeners.FindOrAdd(Event.TriggerId).AddUnique(Trigger.Id);
			}
		}
	}
}

void FWorldBuilderTriggerIndex::AddCauses(const FWorldBuilderTrigger& Trigger, const int32 Place, const EWorldBuilderTriggerPart Part)
{
	const TArray<FWorldBuilderStatement>& Actions = Trigger.GetStatements(EWorldBuilderStatementRole::Action, Part);
	bool bHasBlock = false;
	for (int32 Line = 0; Trigger.bIsEnabled && Line < Actions.Num(); ++Line)
	{
		const FWorldBuilderStatement& Action = Actions[Line];
		bHasBlock |= WorldBuilderBlocks::GetIsOpener(Action.Kind);
		const bool bIsOwnEnd = Trigger.bIsForObjective && (Action.Kind == EWorldBuilderStatementKind::CompleteThisObjective
			|| Action.Kind == EWorldBuilderStatementKind::FailThisObjective);
		const int32 Key = bIsOwnEnd ? Trigger.Objective : WorldBuilderTriggerIndexPrivate::FindKeyOf(Action);
		if (Key == INDEX_NONE || not WorldBuilderBlocks::GetIsLive(Actions, Line))
		{
			continue;
		}
		const FCause Cause{Place, Part, Line, not bHasBlock};
		M_Causes.FindOrAdd({Action.Kind, Key}).Add(Cause);
		if (bHasBlock)
		{
			M_Hidden.FindOrAdd(Place).Add(Cause);
		}
		if (Action.Kind == EWorldBuilderStatementKind::SetSwitchVariable)
		{
			M_Switches.Add({Key, Action.Switch});
		}
	}
}

bool FWorldBuilderTriggerIndex::GetSetsSwitch(const int32 VariableId, const EWorldBuilderSwitch Value) const
{
	return M_Switches.Contains({VariableId, Value});
}

TConstArrayView<FWorldBuilderTriggerIndex::FCause> FWorldBuilderTriggerIndex::FindCauses(const EWorldBuilderStatementKind Action,
                                                                                         const int32 Key) const
{
	const TArray<FCause>* const Found = M_Causes.Find({Action, Key});
	return Found ? TConstArrayView<FCause>(*Found) : TConstArrayView<FCause>();
}

TConstArrayView<int32> FWorldBuilderTriggerIndex::FindListeners(const int32 TriggerId) const
{
	const TArray<int32>* const Found = M_Listeners.Find(TriggerId);
	return Found ? TConstArrayView<int32>(*Found) : TConstArrayView<int32>();
}

int32 FWorldBuilderTriggerIndex::FindTrigger(const int32 Id) const
{
	const int32* const Place = M_Places.Find(Id);
	return Place ? *Place : INDEX_NONE;
}

int32 FWorldBuilderTriggerIndex::FindDecider(const int32 Objective) const
{
	const int32* const Place = M_Deciders.Find(Objective);
	return Place ? *Place : INDEX_NONE;
}

bool FWorldBuilderTriggerIndex::GetStartsItself(const FWorldBuilderTrigger& Trigger) const
{
	const int32 Own = FindTrigger(Trigger.Id);
	const bool bHasConditions = Algo::AnyOf(Trigger.Conditions, &FWorldBuilderStatement::bIsEnabled);
	return bHasConditions || not Algo::AnyOf(FindCauses(EWorldBuilderStatementKind::StartObjective, Trigger.Objective),
	                                         [Own](const FCause& Cause) { return Cause.Trigger != Own; });
}
