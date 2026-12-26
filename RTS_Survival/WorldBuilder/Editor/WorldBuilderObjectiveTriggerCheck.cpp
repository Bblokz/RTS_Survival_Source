// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderObjectiveTriggerCheck.h"

#include "Algo/AnyOf.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderBlocks.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderObjectiveTrigger.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderStatementTable.h"

#define LOCTEXT_NAMESPACE "WorldBuilderObjectiveTriggerCheck"

namespace WorldBuilderObjectiveTriggerCheckPrivate
{
	using EKind = EWorldBuilderStatementKind;
	using EPart = EWorldBuilderTriggerPart;
	using ERole = EWorldBuilderStatementRole;
	using FProblems = TArray<FWorldBuilderObjectiveTriggerProblem>;

	constexpr bool bError = true;
	constexpr bool bAdvice = false;

	bool GetHasEnabled(const TArray<FWorldBuilderStatement>& Statements)
	{
		return Algo::AnyOf(Statements, &FWorldBuilderStatement::bIsEnabled);
	}

	/** An action that a part cannot do without. In an If/Then/Else it may not run, and then the objective would stay open forever. */
	void CheckAction(const FWorldBuilderTrigger& Trigger, const EPart Part, const EKind Kind, FProblems& Problems)
	{
		const TArray<FWorldBuilderStatement>& Actions = Trigger.GetStatements(ERole::Action, Part);
		int32 InIf = INDEX_NONE;
		for (int32 Line = 0; Line < Actions.Num(); ++Line)
		{
			if (Actions[Line].Kind == Kind && WorldBuilderBlocks::GetIsSure(Actions, Line))
			{
				return;
			}
			const bool bIsInIf = Actions[Line].Kind == Kind && WorldBuilderBlocks::GetIsLive(Actions, Line);
			InIf = bIsInIf ? Line : InIf;
		}
		const int32 Outer = InIf == INDEX_NONE ? INDEX_NONE : WorldBuilderBlocks::FindOuter(Actions, InIf);
		const bool bIsInLoop = Outer != INDEX_NONE && Actions[Outer].Kind != EKind::IfBlock;
		const FText OnlyInBlock = bIsInLoop ? LOCTEXT("OnlyInLoop", "The action \"{0}\" must stand outside of the loop.")
		                                    : LOCTEXT("OnlyInIf", "The action \"{0}\" must stand outside of the If.");
		const FText Message = InIf == INDEX_NONE ? LOCTEXT("NoSuchAction", "The action \"{0}\" is missing.") : OnlyInBlock;
		Problems.Add({FText::Format(Message, WorldBuilderStatements::Get(Kind).Name), bError, {ERole::Action, InIf, Part}});
	}

	/** Finds what is missing in the Complete or the Fail part. */
	void CheckPart(const FWorldBuilderTrigger& Trigger, const EPart Part, FProblems& Problems)
	{
		if (not GetHasEnabled(Trigger.GetStatements(ERole::Condition, Part)))
		{
			Problems.Add({LOCTEXT("NoCondition", "There is no condition."), bError, {ERole::Condition, INDEX_NONE, Part}});
		}
		CheckAction(Trigger, Part, WorldBuilderObjectiveTriggers::GetDecidingAction(Part), Problems);
	}
}

FText WorldBuilderObjectiveTriggerCheck::GetPartName(const EWorldBuilderTriggerPart Part)
{
	switch (Part)
	{
	case EWorldBuilderTriggerPart::Complete: return LOCTEXT("Complete", "Complete Objective");
	case EWorldBuilderTriggerPart::Fail: return LOCTEXT("Fail", "Fail Objective");
	default: return LOCTEXT("Start", "On Objective Start");
	}
}

FText WorldBuilderObjectiveTriggerCheck::NamePart(const FWorldBuilderTrigger& Trigger, const FWorldBuilderStatementPlace& Place,
                                                  const FText& Text)
{
	const bool bIsTrigger = Place.Part == EWorldBuilderTriggerPart::Main && Place.Role == EWorldBuilderStatementRole::Event;
	if (not Trigger.bIsForObjective || bIsTrigger)
	{
		return Text;
	}
	const bool bIsStart = Place.Part == EWorldBuilderTriggerPart::Main && Place.Role == EWorldBuilderStatementRole::Condition;
	return FText::Format(LOCTEXT("InPart", "{0}: {1}"), bIsStart ? LOCTEXT("StartsWhen", "Objective starts when") : GetPartName(Place.Part),
	                     Text);
}

TArray<FWorldBuilderObjectiveTriggerProblem> WorldBuilderObjectiveTriggerCheck::Find(
	const FWorldBuilderMission& Mission, const int32 Trigger, const TArray<bool>& Possible, const TArray<bool>& Sure, const bool bIsComplete)
{
	using namespace WorldBuilderObjectiveTriggerCheckPrivate;
	FProblems Problems;
	const FWorldBuilderTrigger& Each = Mission.Triggers[Trigger];
	if (Each.Objective == INDEX_NONE)
	{
		Problems.Add({LOCTEXT("NoObjective", "It belongs to no objective."), bError, {}});
	}
	CheckAction(Each, EPart::Main, EKind::SetThisTitle, Problems);
	CheckPart(Each, EPart::Complete, Problems);
	if (WorldBuilderObjectiveTriggers::GetHasFailPart(Each))
	{
		CheckPart(Each, EPart::Fail, Problems);
	}
	if (not bIsComplete || Each.Objective == INDEX_NONE)
	{
		return Problems;
	}
	if (not Possible[Trigger])
	{
		Problems.Add({LOCTEXT("NeverStarts", "The objective can never start."), bError, {}});
		return Problems;
	}
	for (const EPart Part : {EPart::Complete, EPart::Fail})
	{
		if (not WorldBuilderObjectiveTriggers::GetIsReady(Each, Part) || WorldBuilderTriggers::GetIsPartPossible(Mission, Sure, Trigger, Part))
		{
			continue;
		}
		const bool bCanBe = WorldBuilderTriggers::GetIsPartPossible(Mission, Possible, Trigger, Part);
		Problems.Add({
			bCanBe ? LOCTEXT("NotAlways", "May never happen, because its force does not come at every difficulty.")
			       : LOCTEXT("Impossible", "Its conditions can never be true."),
			bCanBe ? bAdvice : bError, {ERole::Condition, INDEX_NONE, Part}
		});
	}
	return Problems;
}

#undef LOCTEXT_NAMESPACE
