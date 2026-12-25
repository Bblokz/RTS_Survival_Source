// Copyright (C) Bas Blokzijl - All rights reserved.

// Steps of the automatic builder test for actions that find their place in the match. The play test looks where they were.

#include "WorldBuilderEditorTestSubsystem.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderEditor.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderTriggerCheck.h"
#include "RTS_Survival/WorldBuilder/UI/W_WorldBuilder.h"
#include "RTS_Survival/WorldBuilder/UI/W_WorldBuilderTriggers.h"
#include "WorldBuilderEditorTestPlaces.h"

namespace WorldBuilderEditorPlaceStepsPrivate
{
	using namespace WorldBuilderEditorTestPlaces;
	using EKind = EWorldBuilderStatementKind;
	using EField = EWorldBuilderField;
	using EPlace = EWorldBuilderPlaceKind;
	using ERole = EWorldBuilderStatementRole;
	using ESide = EWorldBuilderTriggerSide;
	using FCommands = FWorldBuilderTriggerEditor;

	/** Adds an action to the chosen trigger, with a way to find its place. */
	void AddPlaceLine(FCommands& Commands, const EKind Kind, const TFunctionRef<void(FWorldBuilderStatement&)> Change)
	{
		Commands.AddStatement(Kind);
		Commands.EditStatement(FText::GetEmpty(), [&Commands, &Change](FWorldBuilderStatement& Action)
		{
			Change(Action);
			Commands.FillPlace(Action);
		});
	}

	/** Adds a trigger that comes right after the start, when everybody has loaded. */
	void AddPlaceTrigger(FCommands& Commands, const TCHAR* const Name, const float Minutes)
	{
		constexpr bool bIsFinal = true;
		Commands.AddTrigger();
		Commands.Rename(FString::Printf(TEXT("%s: %s"), PlaceTestName, Name), bIsFinal);
		Commands.AddStatement(EKind::TimePassed);
		Commands.EditStatement(FText::GetEmpty(), [Minutes](FWorldBuilderStatement& Event) { Event.Minutes = Minutes; });
	}

	/** Adds a crate for the player; its amount tells the play test which one it is. */
	void AddCrate(FCommands& Commands, const int32 Amount, const TFunctionRef<void(FWorldBuilderStatement&)> Change)
	{
		AddPlaceLine(Commands, EKind::DropCrate, [Amount, &Change](FWorldBuilderStatement& Action)
		{
			Action.Resource = EWorldBuilderTriggerResource::Metal;
			Action.Amount = Amount;
			Action.Side = ESide::Players;
			Change(Action);
		});
	}

	int32 FindPlaceKey(const FWorldBuilderMission& Mission, const FVector2D& Place)
	{
		const FWorldBuilderPoint* const Found = Mission.Points.FindByPredicate([&Place](const FWorldBuilderPoint& Point)
		{
			return Point.Position == Place;
		});
		return Found ? Found->Key : INDEX_NONE;
	}

	/** @return What the check says about the triggers of this test. */
	FString ListPlaceProblems(const UWorldBuilderEditor& Editor)
	{
		FString Problems;
		for (const FWorldBuilderTriggerIssue& Found : WorldBuilderTriggerCheck::Find(*Editor.GetDocument(), *Editor.GetCatalog()))
		{
			const FString Text = Found.Issue.Text.ToString();
			Problems += Text.Contains(PlaceTestName) ? Text + TEXT(" ") : FString();
		}
		return Problems;
	}
}

void UWorldBuilderEditorTestSubsystem::AddPlaceTriggerSteps()
{
	using namespace WorldBuilderEditorPlaceStepsPrivate;
	constexpr bool bPicture = true;
	/** Opens the last action of one of the triggers. */
	const auto Select = [this](const TCHAR* const Name)
	{
		M_Widget->GetTriggerScreen()->ClosePopup();
		FCommands& Commands = M_Editor->GetMission().GetTriggers();
		for (const FWorldBuilderTrigger& Trigger : M_Editor->GetDocument()->Mission.Triggers)
		{
			if (Trigger.Name == FString::Printf(TEXT("%s: %s"), PlaceTestName, Name))
			{
				Commands.SelectTrigger(Trigger.Id);
				Commands.SelectStatement({ERole::Action, Trigger.Actions.Num() - 1});
				return;
			}
		}
		Check(false, TEXT("place_trigger_is_there"), Name);
	};
	M_Steps.Add({TEXT("place_screen"), [this]
	{
		// The trigger screen opens after the step that chooses its tool.
		M_Editor->GetSettings().Tool = EWorldBuilderTool::Triggers;
		M_Editor->ApplySettings();
		M_Editor->GetMission().GetTriggers().ReturnToScreen();
	}, false});
	M_Steps.Add({TEXT("place_test"), [this] { StepPlaceTriggers(); }, false});
	M_Steps.Add({TEXT("12f_place_same"), [Select] { Select(PlaceInRegion); }, bPicture});
	M_Steps.Add({TEXT("12f_place_between"), [Select] { Select(PlaceBetween); }, bPicture});
	M_Steps.Add({TEXT("12f_place_line"), [Select] { Select(PlaceOnLine); }, bPicture});
	M_Steps.Add({TEXT("12f_place_unit"), [Select] { Select(PlaceOfForce); }, bPicture});
	M_Steps.Add({TEXT("12f_place_search"), [Select] { Select(PlaceOfFound); }, bPicture});
	M_Steps.Add({TEXT("12f_place_search_end"), [this] { M_Widget->GetTriggerScreen()->ScrollFieldsToEnd(); }, bPicture});
	M_Steps.Add({TEXT("12f_place_picker"), [this, Select]
	{
		Select(PlaceOnLine);
		M_Widget->GetTriggerScreen()->OpenValuePicker(EField::PlaceKind);
	}, bPicture});
	// The screen does what a key asks for in the next frame.
	M_Steps.Add({TEXT("place_duplicate_key"), [this, Select]
	{
		Select(PlaceBetween);
		FCommands& Commands = M_Editor->GetMission().GetTriggers();
		Commands.SelectTrigger(Commands.GetSelectedTrigger());
		M_TriggersBefore = M_Editor->GetDocument()->Mission.Triggers.Num();
		const FModifierKeysState Ctrl(false, false, true, false, false, false, false, false, false);
		M_Widget->GetTriggerScreen()->PressKey(FKeyEvent(EKeys::D, Ctrl, 0, false, 0, 0));
	}, false});
	M_Steps.Add({TEXT("12f_place_duplicate"), [this] { StepDuplicate(); }, bPicture});
	M_Steps.Add({TEXT("place_duplicate_back"), [this]
	{
		M_Editor->Undo();
		Check(M_Editor->GetDocument()->Mission.Triggers.Num() == M_TriggersBefore, TEXT("undo_duplicate"));
	}, false});
	M_Steps.Add({TEXT("place_end"), [this]
	{
		M_Widget->GetTriggerScreen()->ClosePopup();
		M_Widget->CloseTriggerScreen();
		M_Editor->GetSettings().Tool = EWorldBuilderTool::Objectives;
		M_Editor->ApplySettings();
	}, false});
}

void UWorldBuilderEditorTestSubsystem::StepPlaceTriggers()
{
	using namespace WorldBuilderEditorPlaceStepsPrivate;
	const FWorldBuilderMission& Mission = M_Editor->GetDocument()->Mission;
	FCommands& Commands = M_Editor->GetMission().GetTriggers();
	const int32 Before = Mission.Triggers.Num();
	const int32 Clearing = FindPlaceKey(Mission, CratePlace);
	const int32 Gift = FindPlaceKey(Mission, GiftPlace);
	AddPlaceTrigger(Commands, PlaceInRegion, PlaceTestMinutes);
	AddCrate(Commands, RegionCrate, [Clearing](FWorldBuilderStatement& Action)
	{
		Action.Place.Kind = EPlace::RandomInRegion;
		Action.PointKey = Clearing;
	});
	AddCrate(Commands, SameCrate, [](FWorldBuilderStatement& Action) { Action.Place.Kind = EPlace::SameAsBefore; });
	AddPlaceTrigger(Commands, PlaceBetween, PlaceTestMinutes);
	AddCrate(Commands, BetweenCrate, [Clearing, Gift](FWorldBuilderStatement& Action)
	{
		Action.Place.Kind = EPlace::RandomBetween;
		Action.PointKey = Gift;
		Action.Place.SecondKey = Clearing;
	});
	AddPlaceTrigger(Commands, PlaceOnLine, PlaceTestMinutes);
	const int32 Rally = FindPlaceKey(Mission, RallyPlace);
	const int32 Cold = FindPlaceKey(Mission, FreezePlace);
	AddCrate(Commands, LineCrate, [Clearing, Rally, Cold](FWorldBuilderStatement& Action)
	{
		Action.Place.Kind = EPlace::ClosestOnLine;
		Action.PointKey = Clearing;
		Action.Place.SecondKey = Rally;
		Action.Place.NearKey = Cold;
	});
	AddUnitPlaceTriggers();
	Check(Mission.Triggers.Num() == Before + PlaceTests, TEXT("place_test_is_added"), FString::FromInt(Mission.Triggers.Num() - Before));
	const FString Problems = ListPlaceProblems(*M_Editor);
	Check(Problems.IsEmpty(), TEXT("place_test_has_no_problems"), Problems);
}

void UWorldBuilderEditorTestSubsystem::AddUnitPlaceTriggers()
{
	using namespace WorldBuilderEditorPlaceStepsPrivate;
	const FWorldBuilderMission& Mission = M_Editor->GetDocument()->Mission;
	FCommands& Commands = M_Editor->GetMission().GetTriggers();
	const FWorldBuilderGroup* const Force = Mission.Groups.FindByPredicate([](const FWorldBuilderGroup& Group)
	{
		return Group.Position == CarePlace;
	});
	const int32 ForceKey = Force ? Force->Key : INDEX_NONE;
	AddPlaceTrigger(Commands, PlaceOfForce, PlaceTestMinutes);
	AddPlaceLine(Commands, EKind::PingPlace, [ForceKey](FWorldBuilderStatement& Action)
	{
		Action.Place.Kind = EPlace::PlacedUnit;
		Action.Place.UnitKey = ForceKey;
	});
	AddPlaceTrigger(Commands, PlaceOfFound, PlaceTestMinutes);
	AddPlaceLine(Commands, EKind::PingPlace, [Near = FindPlaceKey(Mission, GiftPlace)](FWorldBuilderStatement& Action)
	{
		Action.Place.Kind = EPlace::FoundUnit;
		Action.Place.Side = ESide::Players;
		Action.Place.Pick = EWorldBuilderSearchPick::Nearest;
		Action.Place.NearKey = Near;
	});
	// The strike of the other test comes soon after the start.
	AddPlaceTrigger(Commands, PlaceOfEnemy, EnemySearchMinutes);
	AddPlaceLine(Commands, EKind::PingPlace, [Near = FindPlaceKey(Mission, StrikePlace)](FWorldBuilderStatement& Action)
	{
		Action.Place.Kind = EPlace::FoundUnit;
		Action.Place.Side = ESide::Enemy;
		Action.Place.Type = EWorldBuilderSearchType::Infantry;
		Action.Place.Pick = EWorldBuilderSearchPick::Nearest;
		Action.Place.NearKey = Near;
	});
	AddPlaceTrigger(Commands, PlaceOfNobody, PlaceTestMinutes);
	AddPlaceLine(Commands, EKind::PingPlace, [Region = FindPlaceKey(Mission, CratePlace)](FWorldBuilderStatement& Action)
	{
		Action.Place.Kind = EPlace::FoundUnit;
		Action.Place.Side = ESide::Enemy;
		Action.Place.RegionKey = Region;
	});
}

void UWorldBuilderEditorTestSubsystem::StepDuplicate()
{
	const FWorldBuilderTrigger* const Copy = M_Editor->GetMission().GetTriggers().GetTrigger();
	const int32 Triggers = M_Editor->GetDocument()->Mission.Triggers.Num();
	Check(Triggers == M_TriggersBefore + 1 && Copy && Copy->Name.EndsWith(TEXT("(copy)")), TEXT("ctrl_d_duplicates_a_trigger"),
	      FString::Printf(TEXT("%d after %d"), Triggers, M_TriggersBefore));
}

#endif
