// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderObjectiveTexts.h"

#include "WorldBuilderObjectiveProgress.h"
#include "WorldBuilderObjectiveTrigger.h"

#define LOCTEXT_NAMESPACE "WorldBuilderObjectiveTexts"

FText WorldBuilderObjectiveTexts::GetKindName(const EWorldBuilderObjectiveKind Kind)
{
	switch (Kind)
	{
	case EWorldBuilderObjectiveKind::Survive: return LOCTEXT("Survive", "Survive");
	case EWorldBuilderObjectiveKind::Reach: return LOCTEXT("Reach", "Reach a region");
	case EWorldBuilderObjectiveKind::Hold: return LOCTEXT("Hold", "Hold a region");
	case EWorldBuilderObjectiveKind::Protect: return LOCTEXT("Protect", "Protect");
	case EWorldBuilderObjectiveKind::ByTrigger: return LOCTEXT("ByTrigger", "Decided by a trigger");
	default: return LOCTEXT("Destroy", "Destroy");
	}
}

FText WorldBuilderObjectiveTexts::GetKindNote(const EWorldBuilderObjectiveKind Kind)
{
	switch (Kind)
	{
	case EWorldBuilderObjectiveKind::Survive:
		return LOCTEXT("SurviveNote", "Done when the time is over and the headquarters still stands.");
	case EWorldBuilderObjectiveKind::Reach:
		return LOCTEXT("ReachNote", "Done as soon as a squad or vehicle of the player is in the region.");
	case EWorldBuilderObjectiveKind::Hold:
		return LOCTEXT("HoldNote", "The time counts while the player has units in the region and the enemy has none there.");
	case EWorldBuilderObjectiveKind::Protect:
		return LOCTEXT("ProtectNote", "Click buildings and units of a player on the map; they get a green frame. The "
		               "objective fails when one of them, or a whole force, is gone. Squads that stay behind to salvage a wreck or hold a place count as gone.");
	case EWorldBuilderObjectiveKind::ByTrigger:
		return LOCTEXT("ByTriggerNote", "A trigger starts it, sets its title, and says when it is completed or fails.");
	default:
		return LOCTEXT("DestroyNote", "Click things of the enemy on the map: buildings, units, guards and patrols. Everything in a yellow frame "
		               "must be destroyed.");
	}
}

FText WorldBuilderObjectiveTexts::MakeTitle(const EWorldBuilderObjectiveKind Kind, const int32 Number)
{
	switch (Kind)
	{
	case EWorldBuilderObjectiveKind::Survive: return LOCTEXT("SurviveTitle", "Hold out until help arrives");
	case EWorldBuilderObjectiveKind::Reach: return LOCTEXT("ReachTitle", "Reach the marked area");
	case EWorldBuilderObjectiveKind::Hold: return LOCTEXT("HoldTitle", "Hold the marked area");
	case EWorldBuilderObjectiveKind::Protect: return LOCTEXT("ProtectTitle", "Protect the marked targets");
	case EWorldBuilderObjectiveKind::ByTrigger: return FText::Format(LOCTEXT("ByTriggerTitle", "Objective {0}"), Number);
	default: return FText::Format(LOCTEXT("DestroyTitle", "Destroy target {0}"), Number);
	}
}

FString WorldBuilderObjectiveTexts::MakeFreeTitle(const FWorldBuilderMission& Mission, const EWorldBuilderObjectiveKind Kind,
                                                 const int32 Number)
{
	const FString Wanted = MakeTitle(Kind, Number).ToString();
	FString Title = Wanted;
	const auto GetIsTaken = [&Title](const FWorldBuilderObjective& Objective) { return Objective.Title == Title; };
	for (int32 Next = 1; Next <= WorldBuilderMissionLimits::MaxObjectives && Mission.Objectives.ContainsByPredicate(GetIsTaken); ++Next)
	{
		Title = MakeTitle(Kind, Next).ToString();
	}
	return Mission.Objectives.ContainsByPredicate(GetIsTaken) ? Wanted : Title;
}

bool WorldBuilderObjectiveTexts::GetHasMadeTitle(const FWorldBuilderObjective& Objective)
{
	for (int32 Number = 1; Number <= WorldBuilderMissionLimits::MaxObjectives; ++Number)
	{
		if (Objective.Title.Equals(MakeTitle(Objective.Kind, Number).ToString(), ESearchCase::CaseSensitive))
		{
			return true;
		}
	}
	return false;
}

FText WorldBuilderObjectiveTexts::GetRule(const FWorldBuilderObjective& Objective, const FWorldBuilderMission& Mission)
{
	const FWorldBuilderPoint* const Region = Mission.FindRegion(Objective.PointKey);
	const bool bHasName = Region && not Region->Name.TrimStartAndEnd().IsEmpty();
	const FText RegionName = bHasName ? FText::FromString(Region->Name) : LOCTEXT("SomeRegion", "the marked area");
	switch (Objective.Kind)
	{
	case EWorldBuilderObjectiveKind::ByTrigger:
		return FText();
	case EWorldBuilderObjectiveKind::Survive:
		return LOCTEXT("SurviveRule", "Keep the headquarters standing until the time is over.");
	case EWorldBuilderObjectiveKind::Reach:
		return FText::Format(LOCTEXT("ReachRule", "Bring a squad or vehicle to {0}."), RegionName);
	case EWorldBuilderObjectiveKind::Hold:
		return FText::Format(LOCTEXT("HoldRule", "Keep units at {0} and the enemy out of it."), RegionName);
	case EWorldBuilderObjectiveKind::Protect:
		return LOCTEXT("ProtectRule", "Do not lose any of these buildings or forces.");
	default:
		return LOCTEXT("DestroyRule", "Destroy all enemy forces of this objective.");
	}
}

FText WorldBuilderObjectiveTexts::GetTitle(const FWorldBuilderMission& Mission, const int32 Index)
{
	const FString Title = WorldBuilderObjectiveTriggers::GetTitle(Mission, Index);
	if (not Title.TrimStartAndEnd().IsEmpty() || not Mission.Objectives.IsValidIndex(Index))
	{
		return FText::FromString(Title);
	}
	return MakeTitle(Mission.Objectives[Index].Kind, Index + 1);
}

FText WorldBuilderObjectiveTexts::GetProgress(const FWorldBuilderObjective& Objective, const int32 Left)
{
	if (Left == FWorldBuilderObjectiveProgress::Lost)
	{
		return LOCTEXT("Lost", "lost");
	}
	if (Left == FWorldBuilderObjectiveProgress::Done)
	{
		return LOCTEXT("Done", "done");
	}
	if (Left == FWorldBuilderObjectiveProgress::Waiting)
	{
		return FText();
	}
	if (Objective.GetHasTime() && Objective.GetCanBeDone())
	{
		constexpr int32 SecondsPerMinute = 60;
		const FString Clock = FString::Printf(TEXT("%d:%02d"), Left / SecondsPerMinute, Left % SecondsPerMinute);
		return FText::Format(LOCTEXT("TimeLeft", "{0} left"), FText::FromString(Clock));
	}
	switch (Objective.Kind)
	{
	case EWorldBuilderObjectiveKind::Destroy: return FText::Format(LOCTEXT("TargetsLeft", "{0} left"), Left);
	case EWorldBuilderObjectiveKind::Protect: return FText::Format(LOCTEXT("Standing", "{0} standing"), Left);
	default: return FText();
	}
}

#undef LOCTEXT_NAMESPACE
