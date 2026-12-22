// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderTriggerCheck.h"

#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "WorldBuilderValidation.h"

#define LOCTEXT_NAMESPACE "WorldBuilderTriggerCheck"

namespace WorldBuilderTriggerCheckPrivate
{
	void AddIssue(TArray<FWorldBuilderIssue>& Issues, const FText& Text, const bool bIsError)
	{
		FWorldBuilderIssue& Issue = Issues.AddDefaulted_GetRef();
		Issue.Text = Text;
		Issue.bIsError = bIsError;
	}

	/** @return Whether the target of a trigger stands on the map at every difficulty. */
	bool GetIsSureTarget(const FWorldBuilderDocument& Document, const UWorldBuilderCatalog& Catalog, const int32 Key)
	{
		const FWorldBuilderObject* const Object = Document.FindObject(Key);
		const FWorldBuilderCatalogEntry* const Entry = Object ? Catalog.FindEntry(Object->CatalogId) : nullptr;
		const FWorldBuilderGroup* const Group = Document.Mission.FindGroup(Key);
		const bool bIsSureForce = Group && Group->GetCanBeTarget() && Group->GetComesAt(ERTSGameDifficulty::NewToRTS);
		return bIsSureForce || (Entry && Entry->GetIsEnemyBuilding());
	}

	FText DescribeMissingCause(const EWorldBuilderTriggerCause Cause, const int32 Number)
	{
		switch (Cause)
		{
		case EWorldBuilderTriggerCause::EnterRegion:
			return FText::Format(LOCTEXT("NoRegion", "Trigger {0} has no region: place a circle or box with Points and choose it."),
			                     Number);
		case EWorldBuilderTriggerCause::Destroyed:
			return FText::Format(LOCTEXT("NoTarget", "Trigger {0} waits for nothing: click an enemy building, guard or patrol on "
			                             "the map."), Number);
		default:
			return FText::Format(LOCTEXT("NoObjective", "Trigger {0} can never happen: choose an objective that starts and can be "
			                             "done."), Number);
		}
	}

	/** @return The mission without the targets that stay away on easier matches. */
	FWorldBuilderMission WithSureTargets(const FWorldBuilderDocument& Document, const UWorldBuilderCatalog& Catalog)
	{
		FWorldBuilderMission Mission = Document.Mission;
		for (FWorldBuilderTrigger& Trigger : Mission.Triggers)
		{
			Trigger.TargetKey = GetIsSureTarget(Document, Catalog, Trigger.TargetKey) ? Trigger.TargetKey : INDEX_NONE;
		}
		return Mission;
	}

	/** A player who starts in the region makes the trigger happen at once. */
	void CheckRegionAtStart(const FWorldBuilderDocument& Document, const int32 Index, TArray<FWorldBuilderIssue>& Issues)
	{
		const FWorldBuilderTrigger& Trigger = Document.Mission.Triggers[Index];
		const TArray<FWorldBuilderStart>& Starts = Document.Header.Starts;
		const FWorldBuilderPoint* const Region = Document.Mission.FindRegion(Trigger.PointKey);
		if (Trigger.Cause != EWorldBuilderTriggerCause::EnterRegion || not Region || Starts.IsEmpty())
		{
			return;
		}
		const bool bIsCoop = Document.Header.Type == EWorldBuilderMapType::Coop;
		const bool bHoldsStart = Region->GetContains(Starts[0].Position)
			|| (bIsCoop && Starts.IsValidIndex(1) && Region->GetContains(Starts[1].Position));
		if (bHoldsStart)
		{
			constexpr bool bIsError = false;
			AddIssue(Issues, FText::Format(LOCTEXT("EnteredAtStart", "A player starts inside the region of trigger {0}, so it "
			                                       "happens at once."), Index + 1), bIsError);
		}
	}
}

void WorldBuilderTriggerCheck::Check(const FWorldBuilderDocument& Document, const UWorldBuilderCatalog& Catalog,
                                     TArray<FWorldBuilderIssue>& Issues)
{
	using namespace WorldBuilderTriggerCheckPrivate;
	const FWorldBuilderMission& Mission = Document.Mission;
	const TArray<bool> Possible = WorldBuilderTriggers::ListPossible(Mission);
	const TArray<bool> Sure = WorldBuilderTriggers::ListPossible(WithSureTargets(Document, Catalog));
	for (int32 Index = 0; Index < Mission.Triggers.Num(); ++Index)
	{
		const FWorldBuilderTrigger& Trigger = Mission.Triggers[Index];
		if (not Possible[Index])
		{
			AddIssue(Issues, DescribeMissingCause(Trigger.Cause, Index + 1), true);
		}
		else if (not Sure[Index])
		{
			AddIssue(Issues, FText::Format(LOCTEXT("NotAlways", "Trigger {0} does not happen on easier matches, because its enemy "
			                                       "stays away there."), Index + 1), false);
		}
		if (not Trigger.GetHasResult())
		{
			AddIssue(Issues, FText::Format(LOCTEXT("NoResult", "Nothing follows from trigger {0}: choose what it does."), Index + 1),
			         true);
		}
		CheckRegionAtStart(Document, Index, Issues);
	}
	for (int32 Index = 0; Index < Mission.Objectives.Num(); ++Index)
	{
		if (not WorldBuilderTriggers::GetCanObjectiveStart(Mission, Sure, Index))
		{
			AddIssue(Issues, FText::Format(LOCTEXT("NeverStarts", "Objective {0} may never start: it needs a trigger that happens at "
			                                       "every difficulty."), Index + 1), true);
		}
	}
}

#undef LOCTEXT_NAMESPACE
