// Copyright (C) Bas Blokzijl - All rights reserved.

// The objectives panel and the rules for the players of UW_WorldBuilder.

#include "W_WorldBuilder.h"

#include "Components/PanelWidget.h"
#include "Components/TextBlock.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderObjectiveTexts.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderObjectiveTrigger.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderUnitLimit.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderTriggerChoices.h"
#include "WorldBuilderControls.h"
#include "WorldBuilderNumberRow.h"

#define LOCTEXT_NAMESPACE "WorldBuilderObjectivePanels"

namespace WorldBuilderObjectivePanelsPrivate
{
	constexpr float MostMinutes = 30.f;
	constexpr float MinutesStep = 0.5f;
	constexpr float WholeWidth = 0.f;
	constexpr float DescriptionHeight = 110.f;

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

	/** @return Words for the time that stands for no limit. */
	FText GetObjectiveTimeWord(const EWorldBuilderObjectiveKind Kind, const float Minutes)
	{
		return Kind == EWorldBuilderObjectiveKind::Protect && Minutes <= 0.f ? LOCTEXT("WholeMatch", "whole match") : FText();
	}
}

void UW_WorldBuilder::EditObjectiveText(const int32 Index, FString FWorldBuilderObjective::* const Which, const FText& Text)
{
	constexpr bool bIsFinal = false;
	M_Editor->GetMission().Edit(LOCTEXT("ObjectiveTitleEdit", "Objective text"), [&](FWorldBuilderMission& Mission)
	{
		if (Mission.Objectives.IsValidIndex(Index))
		{
			Mission.Objectives[Index].*Which = Text.ToString();
		}
	}, bIsFinal);
}

void UW_WorldBuilder::BuildObjectivesPanel(UPanelWidget& Body)
{
	const FWorldBuilderMission& Mission = M_Editor->GetDocument()->Mission;
	const TArray<FWorldBuilderObjective>& Objectives = Mission.Objectives;
	const int32 Selected = M_Editor->GetMission().GetSelectedObjective();
	M_PanelNote->SetText(FText::Format(LOCTEXT("ObjectiveCount", "{0} / {1}"), Objectives.Num(),
	                                   WorldBuilderMissionLimits::MaxObjectives));
	for (int32 Index = 0; Index < Objectives.Num(); ++Index)
	{
		const FText Format = Objectives[Index].bIsBonus ? LOCTEXT("BonusLine", "{0}. {1} (bonus)") : LOCTEXT("ObjectiveLine", "{0}. {1}");
		const FText Name = FText::Format(Format, Index + 1, WorldBuilderObjectiveTexts::GetTitle(Mission, Index));
		const FText Label = WorldBuilderObjectiveTriggers::GetLacksTrigger(Mission, Index)
			                    ? FText::Format(LOCTEXT("LineNeedsTrigger", "{0} (!)"), Name)
			                    : Name;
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
	const bool bIsByTrigger = Objective.Kind == EWorldBuilderObjectiveKind::ByTrigger;
	if (not bIsByTrigger && WorldBuilderTriggers::GetIsObjectiveHeld(M_Editor->GetDocument()->Mission, Index))
	{
		Parts().AddNote(Body, LOCTEXT("HeldObjective", "Started by a trigger"));
	}
	if (not bIsByTrigger)
	{
		AddObjectiveTexts(Body, Objective, Index);
	}
	AddObjectiveKinds(Body, Objective.Kind);
	if (bIsByTrigger)
	{
		AddObjectiveTrigger(Body, Index);
	}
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
	Parts().AddCheck(Body, LOCTEXT("Bonus", "Bonus objective"), Objective.bIsBonus, [this, Index]
	{
		M_Editor->GetMission().Edit(LOCTEXT("BonusEdit", "Bonus objective"), [Index](FWorldBuilderMission& Mission)
		{
			if (Mission.Objectives.IsValidIndex(Index))
			{
				Mission.Objectives[Index].bIsBonus = not Mission.Objectives[Index].bIsBonus;
			}
		});
	}, LOCTEXT("BonusTip", "Not needed to win, and the match goes on when it fails."));
	AddTriggerUsers(Body, EWorldBuilderField::Objective, Index);
	Parts().AddButtonRow(Body, {Parts().MakeButton(LOCTEXT("RemoveObjective", "Remove this objective"), false, [this, Index]
	{
		M_Editor->GetMission().FinishEdit();
		M_Editor->GetMission().RemoveObjective(Index);
	})});
}

void UW_WorldBuilder::AddObjectiveKinds(UPanelWidget& Body, const EWorldBuilderObjectiveKind Chosen)
{
	using EKind = EWorldBuilderObjectiveKind;
	Parts().AddHeading(Body, LOCTEXT("Kind", "What to do"));
	const auto MakeKind = [this, Chosen](const EKind Kind)
	{
		UWorldBuilderButton* const Button = Parts().MakeButton(WorldBuilderObjectiveTexts::GetKindName(Kind), Chosen == Kind, [this, Kind]
		{
			M_Editor->GetMission().SetObjectiveKind(Kind);
		});
		Parts().AddTip(*Button, WorldBuilderObjectiveTexts::GetKindNote(Kind));
		return Button;
	};
	Parts().AddButtonRow(Body, {MakeKind(EKind::Destroy), MakeKind(EKind::Survive), MakeKind(EKind::Protect)});
	Parts().AddButtonRow(Body, {MakeKind(EKind::Reach), MakeKind(EKind::Hold)});
	Parts().AddButtonRow(Body, {MakeKind(EKind::ByTrigger)});
}

void UW_WorldBuilder::AddObjectiveTexts(UPanelWidget& Body, const FWorldBuilderObjective& Objective, const int32 Index)
{
	using namespace WorldBuilderObjectivePanelsPrivate;
	Parts().AddHeading(Body, LOCTEXT("ObjectiveTitle", "Title"));
	UWorldBuilderField* const Title = Parts().MakeField(FText::FromString(Objective.Title));
	Title->InitAction(WorldBuilderMissionLimits::MaxTitleLength, [this, Index](const FText& Text)
	{
		EditObjectiveText(Index, &FWorldBuilderObjective::Title, Text);
	}, [this] { M_Editor->GetMission().FinishEdit(); });
	Parts().AddSpaced(Body, *Title, 0.f);
	Parts().AddHeading(Body, LOCTEXT("ObjectiveDescription", "Description"));
	UWorldBuilderTextArea* const Description = Parts().MakeTextArea(FText::FromString(Objective.Description), FText());
	Description->InitAction(WorldBuilderMissionLimits::MaxDescriptionLength, [this, Index](const FText& Text)
	{
		EditObjectiveText(Index, &FWorldBuilderObjective::Description, Text);
	}, [this] { M_Editor->GetMission().FinishEdit(); });
	Parts().AddSpaced(Body, *Parts().MakeSized(*Description, WholeWidth, DescriptionHeight), 0.f);
}

void UW_WorldBuilder::AddObjectiveTrigger(UPanelWidget& Body, const int32 Index)
{
	const FWorldBuilderMission& Mission = M_Editor->GetDocument()->Mission;
	const bool bLacksTrigger = WorldBuilderObjectiveTriggers::GetLacksTrigger(Mission, Index);
	UTextBlock* const Heading = Parts().AddHeading(
		Body, bLacksTrigger ? LOCTEXT("ObjectiveNeedsTrigger", "Trigger (!)") : LOCTEXT("ObjectiveTrigger", "Trigger"), bLacksTrigger);
	if (bLacksTrigger)
	{
		Parts().AddTip(*Heading, LOCTEXT("NeedsTriggerTip", "Make a trigger or choose one. Without it this objective never ends."));
	}
	int32 BoundId = INDEX_NONE;
	for (const FWorldBuilderTrigger& Trigger : Mission.Triggers)
	{
		const bool bIsBound = Trigger.bIsForObjective && Trigger.Objective == Index;
		const bool bIsFree = Trigger.bIsForObjective && Trigger.Objective == INDEX_NONE;
		if (not bIsBound && not bIsFree)
		{
			continue;
		}
		BoundId = bIsBound ? Trigger.Id : BoundId;
		const FText Name = WorldBuilderTriggerChoices::GetTriggerName(Trigger);
		Parts().AddButtonRow(Body, {Parts().MakeButton(Name, bIsBound, [this, Index, Id = Trigger.Id]
		{
			M_Editor->GetMission().GetTriggers().BindObjective(Id, Index);
			bM_NeedsRefresh = true;
		})});
	}
	if (BoundId != INDEX_NONE)
	{
		Parts().AddButtonRow(Body, {Parts().MakeButton(LOCTEXT("OpenObjectiveTrigger", "Open the trigger"), false, [this, BoundId]
		{
			M_Editor->GetMission().FinishEdit();
			OpenTrigger(BoundId);
		})});
		return;
	}
	const bool bHasRoom = Mission.Triggers.Num() < WorldBuilderTriggerLimits::MaxTriggers;
	Parts().AddButtonRow(Body, {Parts().MakeButton(LOCTEXT("NewObjectiveTrigger", "New trigger"), bLacksTrigger, [this, Index]
	{
		FWorldBuilderTriggerEditor& Triggers = M_Editor->GetMission().GetTriggers();
		if (Triggers.AddObjectiveTrigger(Index))
		{
			OpenTrigger(Triggers.GetSelectedTrigger());
		}
	}, bHasRoom)});
}

void UW_WorldBuilder::AddObjectiveTime(UPanelWidget& Body, const FWorldBuilderObjective& Objective)
{
	using namespace WorldBuilderObjectivePanelsPrivate;
	const EWorldBuilderObjectiveKind Kind = Objective.Kind;
	// Buildings can also need protection for as long as the match lasts.
	FWorldBuilderNumberSetup Time;
	Time.Label = LOCTEXT("ObjectiveTime", "Time");
	Time.Min = Kind == EWorldBuilderObjectiveKind::Protect ? 0.f : WorldBuilderMissionLimits::MinObjectiveMinutes;
	Time.Max = WorldBuilderMissionLimits::MaxMinutes;
	Time.SliderMax = MostMinutes;
	Time.Step = MinutesStep;
	Time.Value = Objective.Minutes;
	Time.bIsTime = true;
	Time.BoxScale = WorldBuilderNumberRow::MinutesScale;
	Time.Word = [Kind](const float Value) { return GetObjectiveTimeWord(Kind, Value); };
	Time.Action = [this](const float Value, const bool bIsFinal) { M_Editor->GetMission().SetObjectiveMinutes(Value, bIsFinal); };
	WorldBuilderNumberRow::Add(Parts(), Body, Time);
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
		Parts().AddNote(Body, LOCTEXT("NoRegions", "No regions"));
		return;
	}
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

void UW_WorldBuilder::AddMatchRules(UPanelWidget& Body)
{
	Parts().AddHeading(Body, LOCTEXT("MatchRules", "Match"));
	const FText Tip = FText::Format(LOCTEXT("NoUnitLimitTip", "Off: a side with {0} units gets no more from this map."),
	                                WorldBuilderUnitLimit::MaxUnits);
	Parts().AddCheck(Body, LOCTEXT("NoUnitLimit", "No unit limit"), not M_Editor->GetDocument()->Mission.MatchRules.bHasUnitLimit, [this]
	{
		M_Editor->GetMission().Edit(LOCTEXT("UnitLimitEdit", "Unit limit"), [](FWorldBuilderMission& Mission)
		{
			Mission.MatchRules.bHasUnitLimit = not Mission.MatchRules.bHasUnitLimit;
		});
	}, Tip);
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
	constexpr float ResourceStep = 50.f;
	FWorldBuilderNumberSetup Resource;
	Resource.Label = Label;
	Resource.Min = static_cast<float>(Least);
	Resource.Max = static_cast<float>(WorldBuilderMissionLimits::MaxStartResource);
	Resource.Step = ResourceStep;
	Resource.Value = static_cast<float>(M_Editor->GetDocument()->Mission.PlayerRules.*Amount);
	Resource.Action = [this, Amount](const float Value, const bool bIsFinal)
	{
		EditPlayerRules([Value, Amount](FWorldBuilderPlayerRules& Changed) { Changed.*Amount = FMath::RoundToInt32(Value); }, bIsFinal);
	};
	WorldBuilderNumberRow::Add(Parts(), Body, Resource);
}

#undef LOCTEXT_NAMESPACE
