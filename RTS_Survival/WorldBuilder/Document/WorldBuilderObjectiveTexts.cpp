// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderObjectiveTexts.h"

#include "WorldBuilderObjectiveProgress.h"

#define LOCTEXT_NAMESPACE "WorldBuilderObjectiveTexts"

FText WorldBuilderObjectiveTexts::GetKindName(const EWorldBuilderObjectiveKind Kind)
{
	switch (Kind)
	{
	case EWorldBuilderObjectiveKind::Survive: return LOCTEXT("Survive", "Survive");
	case EWorldBuilderObjectiveKind::Reach: return LOCTEXT("Reach", "Reach a region");
	case EWorldBuilderObjectiveKind::Hold: return LOCTEXT("Hold", "Hold a region");
	case EWorldBuilderObjectiveKind::Protect: return LOCTEXT("Protect", "Protect");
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
		return LOCTEXT("ProtectNote", "Click enemy buildings on the map: those in a green frame belong to the "
		               "player from the start. The match is lost when one of them is destroyed.");
	default:
		return LOCTEXT("DestroyNote", "Click enemy buildings, guards and patrols on the map: everything in a yellow frame "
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
	case EWorldBuilderObjectiveKind::Protect: return LOCTEXT("ProtectTitle", "Protect our buildings");
	default: return FText::Format(LOCTEXT("DestroyTitle", "Destroy target {0}"), Number);
	}
}

FText WorldBuilderObjectiveTexts::GetRule(const FWorldBuilderObjective& Objective, const FWorldBuilderMission& Mission)
{
	const FWorldBuilderPoint* const Region = Mission.FindRegion(Objective.PointKey);
	const FText RegionName = Region ? FText::FromString(Region->Name) : FText();
	switch (Objective.Kind)
	{
	case EWorldBuilderObjectiveKind::Survive:
		return LOCTEXT("SurviveRule", "Keep the headquarters standing until the time is over.");
	case EWorldBuilderObjectiveKind::Reach:
		return FText::Format(LOCTEXT("ReachRule", "Bring a squad or vehicle to {0}."), RegionName);
	case EWorldBuilderObjectiveKind::Hold:
		return FText::Format(LOCTEXT("HoldRule", "Keep units at {0} and the enemy out of it."), RegionName);
	case EWorldBuilderObjectiveKind::Protect:
		return LOCTEXT("ProtectRule", "Do not lose any of these buildings.");
	default:
		return LOCTEXT("DestroyRule", "Destroy all enemy forces of this objective.");
	}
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
