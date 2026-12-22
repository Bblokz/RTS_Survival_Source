// Copyright (C) Bas Blokzijl - All rights reserved.

// The objectives panel and the rules for the players of UW_WorldBuilder.

#include "W_WorldBuilder.h"

#include "Components/PanelWidget.h"
#include "Components/TextBlock.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderObjectiveTexts.h"
#include "WorldBuilderControls.h"
#include "WorldBuilderTimeTexts.h"

#define LOCTEXT_NAMESPACE "WorldBuilderObjectivePanels"

namespace WorldBuilderObjectivePanelsPrivate
{
	constexpr float MostMinutes = 30.f;

	FText GetUnitKindName(const EWorldBuilderUnitKind Kind)
	{
		switch (Kind)
		{
		case EWorldBuilderUnitKind::Infantry: return LOCTEXT("Infantry", "Infantry");
		case EWorldBuilderUnitKind::TeamWeapons: return LOCTEXT("TeamWeapons", "Team weapons");
		case EWorldBuilderUnitKind::ArmoredCars: return LOCTEXT("ArmoredCars", "Armoured cars");
		case EWorldBuilderUnitKind::LightTanks: return LOCTEXT("LightTanks", "Light tanks");
		case EWorldBuilderUnitKind::MediumTanks: return LOCTEXT("MediumTanks", "Medium tanks");
		case EWorldBuilderUnitKind::HeavyTanks: return LOCTEXT("HeavyTanks", "Heavy tanks");
		default: return LOCTEXT("Aircraft", "Aircraft");
		}
	}

	FText FormatObjectiveTime(const EWorldBuilderObjectiveKind Kind, const float Value)
	{
		const float Minutes = WorldBuilderTimeTexts::RoundMinutes(Value);
		return Kind == EWorldBuilderObjectiveKind::Protect && Minutes <= 0.f
			       ? LOCTEXT("WholeMatch", "whole match")
			       : WorldBuilderTimeTexts::FormatMinutes(Minutes);
	}
}

void UW_WorldBuilder::EditObjectiveTitle(const int32 Index, const FText& Text)
{
	constexpr bool bIsFinal = false;
	M_Editor->GetMission().Edit(LOCTEXT("ObjectiveTitleEdit", "Objective text"), [&](FWorldBuilderMission& Mission)
	{
		if (Mission.Objectives.IsValidIndex(Index))
		{
			Mission.Objectives[Index].Title = Text.ToString();
		}
	}, bIsFinal);
}

void UW_WorldBuilder::BuildObjectivesPanel(UPanelWidget& Body)
{
	const TArray<FWorldBuilderObjective>& Objectives = M_Editor->GetDocument()->Mission.Objectives;
	const int32 Selected = M_Editor->GetMission().GetSelectedObjective();
	M_PanelNote->SetText(FText::Format(LOCTEXT("ObjectiveCount", "{0} / {1}"), Objectives.Num(),
	                                   WorldBuilderMissionLimits::MaxObjectives));
	const bool bIsCoop = M_Editor->GetDocument()->Header.Type == EWorldBuilderMapType::Coop;
	Parts().AddNote(Body, bIsCoop
		                      ? LOCTEXT("ObjectivesCoop", "The players win when every objective is done. Without objectives they "
		                                "must destroy the enemy base. They lose when either headquarters falls.")
		                      : LOCTEXT("ObjectivesNote", "The player wins when every objective is done, and loses when the "
		                                "headquarters falls."));
	for (int32 Index = 0; Index < Objectives.Num(); ++Index)
	{
		const FText Label = FText::Format(LOCTEXT("ObjectiveLine", "{0}. {1}"), Index + 1, FText::FromString(Objectives[Index].Title));
		Parts().AddButtonRow(Body, {Parts().MakeButton(Label, Index == Selected, [this, Index]
		{
			M_Editor->GetMission().FinishEdit();
			M_Editor->GetMission().SelectObjective(Index);
			bM_NeedsRefresh = true;
		})});
	}
	Parts().AddButtonRow(Body, {Parts().MakeButton(LOCTEXT("AddObjective", "Add an objective"), false, [this]
	{
		M_Editor->GetMission().FinishEdit();
		M_Editor->GetMission().AddObjective();
	})});
	if (Objectives.IsValidIndex(Selected))
	{
		AddObjectiveSettings(Body, Objectives[Selected], Selected);
	}
}

void UW_WorldBuilder::AddObjectiveSettings(UPanelWidget& Body, const FWorldBuilderObjective& Objective, const int32 Index)
{
	if (WorldBuilderTriggers::GetIsObjectiveHeld(M_Editor->GetDocument()->Mission, Index))
	{
		Parts().AddNote(Body, LOCTEXT("HeldObjective", "A trigger starts this objective. The player does not see it before that."));
	}
	Parts().AddHeading(Body, LOCTEXT("Kind", "What to do"));
	const auto MakeKind = [this, &Objective](const EWorldBuilderObjectiveKind Kind)
	{
		return Parts().MakeButton(WorldBuilderObjectiveTexts::GetKindName(Kind), Objective.Kind == Kind, [this, Kind]
		{
			M_Editor->GetMission().SetObjectiveKind(Kind);
		});
	};
	Parts().AddButtonRow(Body, {MakeKind(EWorldBuilderObjectiveKind::Destroy), MakeKind(EWorldBuilderObjectiveKind::Survive),
		                     MakeKind(EWorldBuilderObjectiveKind::Protect)});
	Parts().AddButtonRow(Body, {MakeKind(EWorldBuilderObjectiveKind::Reach), MakeKind(EWorldBuilderObjectiveKind::Hold)});
	Parts().AddNote(Body, WorldBuilderObjectiveTexts::GetKindNote(Objective.Kind));
	if (Objective.GetNeedsTargets())
	{
		Parts().AddNote(Body, FText::Format(LOCTEXT("TargetCount", "{0} {0}|plural(one=target,other=targets) chosen."),
		                                    Objective.Targets.Num()));
	}
	if (Objective.GetHasTime())
	{
		AddObjectiveTime(Body, Objective);
	}
	if (Objective.GetNeedsRegion())
	{
		AddObjectiveRegion(Body, Objective.PointKey);
	}
	Parts().AddHeading(Body, LOCTEXT("ObjectiveText", "Text the player reads"));
	UWorldBuilderField* const Title = Parts().MakeField(FText::FromString(Objective.Title));
	Title->InitAction(WorldBuilderMissionLimits::MaxTitleLength, [this, Index](const FText& Text)
	{
		EditObjectiveTitle(Index, Text);
	}, [this] { M_Editor->GetMission().FinishEdit(); });
	Parts().AddSpaced(Body, *Title, RTSSteel::SectionGap);
	Parts().AddButtonRow(Body, {Parts().MakeButton(LOCTEXT("RemoveObjective", "Remove this objective"), false, [this, Index]
	{
		M_Editor->GetMission().FinishEdit();
		M_Editor->GetMission().RemoveObjective(Index);
	})});
}

void UW_WorldBuilder::AddObjectiveTime(UPanelWidget& Body, const FWorldBuilderObjective& Objective)
{
	using namespace WorldBuilderObjectivePanelsPrivate;
	const EWorldBuilderObjectiveKind Kind = Objective.Kind;
	// Buildings can also need protection for as long as the match lasts.
	const float Least = Kind == EWorldBuilderObjectiveKind::Protect ? 0.f : WorldBuilderMissionLimits::MinObjectiveMinutes;
	Parts().AddSlider(Body, {LOCTEXT("ObjectiveTime", "Time"), Least, MostMinutes, Objective.Minutes,
		[Kind](const float Value) { return FormatObjectiveTime(Kind, Value); }, [this, Least](const float Value, const bool bIsFinal)
		{
			M_Editor->GetMission().SetObjectiveMinutes(FMath::Max(Least, WorldBuilderTimeTexts::RoundMinutes(Value)), bIsFinal);
		}});
}

void UW_WorldBuilder::AddObjectiveRegion(UPanelWidget& Body, const int32 PointKey)
{
	Parts().AddHeading(Body, LOCTEXT("ObjectiveRegion", "Region"));
	const bool bHasRegions = M_Editor->GetDocument()->Mission.Points.ContainsByPredicate([](const FWorldBuilderPoint& Point)
	{
		return Point.GetIsRegion();
	});
	if (not bHasRegions)
	{
		Parts().AddNote(Body, LOCTEXT("NoRegions", "This map has no regions yet. Place a circle or a box with Points (7) in the bar above."));
		return;
	}
	Parts().AddNote(Body, LOCTEXT("PickRegion", "Pick one here, or click inside it on the map."));
	constexpr bool bOnlyRegions = true;
	AddPointButtons(Body, PointKey, [this](const int32 Key) { M_Editor->GetMission().SetObjectiveRegion(Key); }, bOnlyRegions);
}

// ------------------------------------------------------------------------------------------- Rules for the players

void UW_WorldBuilder::EditPlayerRules(const TFunctionRef<void(FWorldBuilderPlayerRules&)> Change, const bool bIsFinal)
{
	M_Editor->GetMission().Edit(LOCTEXT("PlayerRulesEdit", "Player settings"), [&Change](FWorldBuilderMission& Mission)
	{
		Change(Mission.PlayerRules);
	}, bIsFinal);
}

void UW_WorldBuilder::AddPlayerRules(UPanelWidget& Body)
{
	using namespace WorldBuilderObjectivePanelsPrivate;
	const FWorldBuilderPlayerRules& Rules = M_Editor->GetDocument()->Mission.PlayerRules;
	Parts().AddHeading(Body, M_Editor->GetDocument()->Header.Type == EWorldBuilderMapType::Coop
		                         ? LOCTEXT("Players", "Players")
		                         : LOCTEXT("Player", "Player"));
	Parts().AddCheck(Body, LOCTEXT("SetsResources", "Choose the starting resources"), Rules.bSetsResources, [this]
	{
		EditPlayerRules([](FWorldBuilderPlayerRules& Changed) { Changed.bSetsResources = not Changed.bSetsResources; });
	});
	if (Rules.bSetsResources)
	{
		AddStartResource(Body, LOCTEXT("Radixite", "Radixite"), WorldBuilderMissionLimits::MinStartRadixite,
		                 &FWorldBuilderPlayerRules::Radixite);
		AddStartResource(Body, LOCTEXT("Metal", "Metal"), 0, &FWorldBuilderPlayerRules::Metal);
		AddStartResource(Body, LOCTEXT("VehicleParts", "Vehicle parts"), 0, &FWorldBuilderPlayerRules::VehicleParts);
	}
	Parts().AddHeading(Body, LOCTEXT("CanTrain", "Units that can be trained"));
	for (int32 Index = 0; Index < static_cast<int32>(EWorldBuilderUnitKind::Count); ++Index)
	{
		const EWorldBuilderUnitKind Kind = static_cast<EWorldBuilderUnitKind>(Index);
		Parts().AddCheck(Body, GetUnitKindName(Kind), not Rules.GetIsBlocked(Kind), [this, Kind]
		{
			EditPlayerRules([Kind](FWorldBuilderPlayerRules& Changed) { Changed.SetIsBlocked(Kind, not Changed.GetIsBlocked(Kind)); });
		});
	}
}

void UW_WorldBuilder::AddStartResource(UPanelWidget& Body, const FText& Label, const int32 Least,
                                       int32 FWorldBuilderPlayerRules::* const Amount)
{
	constexpr float Step = 50.f;
	const auto Round = [](const float Value) { return FMath::RoundToInt32(Value / Step) * static_cast<int32>(Step); };
	const int32 Current = M_Editor->GetDocument()->Mission.PlayerRules.*Amount;
	Parts().AddSlider(Body, {Label, static_cast<float>(Least), static_cast<float>(WorldBuilderMissionLimits::MaxStartResource),
		static_cast<float>(Current), [Round](const float Value) { return FText::AsNumber(Round(Value)); },
		[this, Round, Amount](const float Value, const bool bIsFinal)
		{
			EditPlayerRules([Value, Round, Amount](FWorldBuilderPlayerRules& Changed) { Changed.*Amount = Round(Value); }, bIsFinal);
		}});
}

#undef LOCTEXT_NAMESPACE
