// Copyright (C) Bas Blokzijl - All rights reserved.

// Steps of the automatic builder test for the values that events and actions give to the lines below them. The play test
// looks where the actions with such a value were.

#include "WorldBuilderEditorTestSubsystem.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderOwnIds.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderEditor.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderTriggerCheck.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderUnknownValues.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderUnitRules.h"
#include "RTS_Survival/WorldBuilder/UI/W_WorldBuilder.h"
#include "RTS_Survival/WorldBuilder/UI/W_WorldBuilderTriggers.h"
#include "WorldBuilderEditorTestPlaces.h"

namespace WorldBuilderEditorValueStepsPrivate
{
	using namespace WorldBuilderEditorTestPlaces;
	using EKind = EWorldBuilderStatementKind;
	using EField = EWorldBuilderField;
	using ERole = EWorldBuilderStatementRole;
	using FCommands = FWorldBuilderTriggerEditor;

	void AddValueLine(FCommands& Commands, const EKind Kind, const TFunctionRef<void(FWorldBuilderStatement&)> Change)
	{
		Commands.AddStatement(Kind);
		Commands.EditStatement(FText::GetEmpty(), Change);
	}

	void AddValueTrigger(FCommands& Commands, const TCHAR* const Name)
	{
		constexpr bool bIsFinal = true;
		Commands.AddTrigger();
		Commands.Rename(FString::Printf(TEXT("%s: %s"), ValueTestName, Name), bIsFinal);
	}

	/** Adds a mark on the minimap where the units of the action above are. */
	void AddPingAtMade(FCommands& Commands)
	{
		const FWorldBuilderTrigger& Trigger = *Commands.GetTrigger();
		const int32 Made = WorldBuilderOwnIds::Get(Trigger, Trigger.Actions.Last());
		AddValueLine(Commands, EKind::PingPlace, [Made](FWorldBuilderStatement& Action)
		{
			Action.PointKey = WorldBuilderFields::GetKeyOfMade(Made);
		});
	}

	int32 FindValuePoint(const FWorldBuilderMission& Mission, const FVector2D& Place)
	{
		const FWorldBuilderPoint* const Found = Mission.Points.FindByPredicate([&Place](const FWorldBuilderPoint& Point)
		{
			return Point.Position == Place;
		});
		return Found ? Found->Key : INDEX_NONE;
	}

	FString ListValueProblems(const UWorldBuilderEditor& Editor)
	{
		FString Problems;
		for (const FWorldBuilderTriggerIssue& Found : WorldBuilderTriggerCheck::Find(*Editor.GetDocument(), *Editor.GetCatalog()))
		{
			const FString Text = Found.Issue.Text.ToString();
			Problems += Text.Contains(ValueTestName) ? Text + TEXT(" ") : FString();
		}
		return Problems;
	}
}

void UWorldBuilderEditorTestSubsystem::AddValueSteps()
{
	using namespace WorldBuilderEditorValueStepsPrivate;
	constexpr bool bPicture = true;
	const auto Select = [this](const TCHAR* const Name, const FWorldBuilderStatementPlace& Line)
	{
		M_Widget->GetTriggerScreen()->ClosePopup();
		for (const FWorldBuilderTrigger& Trigger : M_Editor->GetDocument()->Mission.Triggers)
		{
			if (Trigger.Name == FString::Printf(TEXT("%s: %s"), ValueTestName, Name))
			{
				M_Editor->GetMission().GetTriggers().SelectTrigger(Trigger.Id);
				M_Editor->GetMission().GetTriggers().SelectStatement(Line);
			}
		}
	};
	M_Steps.Add({TEXT("value_places"), [this] { StepValuePlaces(); }, false});
	M_Steps.Add({TEXT("value_test"), [this] { StepValueTriggers(); }, false});
	M_Steps.Add({TEXT("12g_values_of_event"), [this, Select]
	{
		Select(ValueOfAttacker, {ERole::Action, 0});
		M_Widget->GetTriggerScreen()->ToggleValues({ERole::Event, 0});
		Check(M_Widget->GetTriggerScreen()->GetShowsValues({ERole::Event, 0}), TEXT("values_fold_out"));
	}, bPicture});
	M_Steps.Add({TEXT("12g_use_value"), [this] { StepUseValue(); }, bPicture});
	M_Steps.Add({TEXT("12g_values_of_action"), [this, Select]
	{
		Select(ValueOfFlown, {ERole::Action, 1});
		M_Widget->GetTriggerScreen()->ToggleValues({ERole::Action, 0});
	}, bPicture});
	M_Steps.Add({TEXT("12g_region_conditions"), [this]
	{
		M_Widget->GetTriggerScreen()->OpenStatementPicker(ERole::Condition);
		M_Widget->GetTriggerScreen()->SearchPicker(TEXT("region"));
	}, bPicture});
	M_Steps.Add({TEXT("12g_variable_types"), [this] { M_Widget->GetTriggerScreen()->OpenVariablePicker(); }, bPicture});
	M_Steps.Add({TEXT("12g_names_on_the_map"), [this]
	{
		M_Widget->GetTriggerScreen()->ClosePopup();
		M_Widget->CloseTriggerScreen();
		M_Editor->GetSettings().Tool = EWorldBuilderTool::Points;
		M_Editor->ApplySettings();
		LookAt(DuelEnemyPlace);
	}, bPicture});
	M_Steps.Add({TEXT("value_end"), [this]
	{
		M_Editor->GetSettings().Tool = EWorldBuilderTool::Objectives;
		M_Editor->ApplySettings();
	}, false});
}

void UWorldBuilderEditorTestSubsystem::StepValuePlaces()
{
	using namespace WorldBuilderEditorValueStepsPrivate;
	M_Editor->GetSettings().Tool = EWorldBuilderTool::Enemy;
	M_Editor->ApplySettings();
	PlaceOwnUnits(DuelPlace);
	M_Editor->GetSettings().Tool = EWorldBuilderTool::Points;
	M_Editor->ApplySettings();
	(void)PlacePoint(TEXT("Duel"), DuelEnemyPlace);
	// The trigger screen opens after the step that chooses its tool.
	M_Editor->GetSettings().Tool = EWorldBuilderTool::Triggers;
	M_Editor->ApplySettings();
	M_Editor->GetMission().GetTriggers().ReturnToScreen();
}

void UWorldBuilderEditorTestSubsystem::StepValueTriggers()
{
	using namespace WorldBuilderEditorValueStepsPrivate;
	const FWorldBuilderMission& Mission = M_Editor->GetDocument()->Mission;
	FCommands& Commands = M_Editor->GetMission().GetTriggers();
	const UWorldBuilderCatalog& Catalog = *M_Editor->GetCatalog();
	const auto FindUnit = [&Catalog](const bool bIsForPlayer, const EWorldBuilderUnitKind Kind)
	{
		const FWorldBuilderUnitEntry* const Found = Catalog.Units.FindByPredicate([bIsForPlayer, Kind](const FWorldBuilderUnitEntry& Unit)
		{
			return Unit.bIsForPlayer == bIsForPlayer && WorldBuilderUnitRules::GetKind(Unit.Unit.ToTrainingOption()) == Kind;
		});
		return Found ? Found->Id : NAME_None;
	};
	const auto AtMinutes = [](const float Minutes) { return [Minutes](FWorldBuilderStatement& Event) { Event.Minutes = Minutes; }; };
	const FWorldBuilderGroup* const Force = Mission.Groups.FindByPredicate([](const FWorldBuilderGroup& Group) { return Group.Position == DuelPlace; });
	const int32 ForceKey = Force ? Force->Key : INDEX_NONE;

	AddValueTrigger(Commands, ValueOfMade);
	AddValueLine(Commands, EKind::TimePassed, AtMinutes(0.4f));
	AddValueLine(Commands, EKind::CreateUnits, [Key = FindValuePoint(Mission, DuelEnemyPlace),
		Unit = FindUnit(false, EWorldBuilderUnitKind::HeavyTanks)](FWorldBuilderStatement& Action)
	{
		Action.PointKey = Key;
		Action.Side = EWorldBuilderTriggerSide::Enemy;
		Action.UnitId = Unit;
		Action.Number = 1;
	});
	AddPingAtMade(Commands);
	const int32 MadeEnemy = Commands.GetStatement()->PointKey;
	AddValueLine(Commands, EKind::OrderAttack, [MadeEnemy, ForceKey](FWorldBuilderStatement& Action)
	{
		Action.SetKey(EField::Attackers, MadeEnemy);
		Action.Place.Kind = EWorldBuilderPlaceKind::PlacedUnit;
		Action.SetKey(EField::PlacedUnit, ForceKey);
	});

	AddValueTrigger(Commands, ValueOfFlown);
	AddValueLine(Commands, EKind::TimePassed, AtMinutes(0.1f));
	AddValueLine(Commands, EKind::FlyInUnits, [Key = FindValuePoint(Mission, RallyPlace),
		Unit = FindUnit(true, EWorldBuilderUnitKind::Infantry)](FWorldBuilderStatement& Action)
	{
		Action.PointKey = Key;
		Action.Side = EWorldBuilderTriggerSide::Players;
		Action.UnitId = Unit;
		Action.Number = 1;
	});
	AddPingAtMade(Commands);

	AddValueTrigger(Commands, ValueOfAttacker);
	AddValueLine(Commands, EKind::TargetWeakened, [ForceKey](FWorldBuilderStatement& Event)
	{
		Event.TargetKey = ForceKey;
		Event.Percent = 99;
	});
	// Never comes in the test; without it the attacker would always be known.
	AddValueLine(Commands, EKind::TimePassed, AtMinutes(500.f));
	AddValueLine(Commands, EKind::PingPlace, [](FWorldBuilderStatement& Action) { Action.PointKey = INDEX_NONE; });
	const FString Problems = ListValueProblems(*M_Editor);
	Check(Problems.Contains(ValueOfAttacker) && not Problems.Contains(ValueOfMade) && not Problems.Contains(ValueOfFlown),
	      TEXT("only_the_empty_place_is_a_problem"), Problems);
}

void UWorldBuilderEditorTestSubsystem::StepUseValue()
{
	using namespace WorldBuilderEditorValueStepsPrivate;
	constexpr bool bIsPlace = true;
	const FCommands& Commands = M_Editor->GetMission().GetTriggers();
	Check(M_Widget->GetTriggerScreen()->UseValue(WorldBuilderFields::Attacker, bIsPlace), TEXT("use_a_value_of_the_event"));
	const FWorldBuilderStatement* const Ping = Commands.GetStatement();
	Check(Ping && Ping->PointKey == WorldBuilderFields::Attacker, TEXT("the_value_is_in_its_field"));
	const FText Unknown = Ping ? WorldBuilderUnknownValues::ExplainLine(*M_Editor->GetDocument(), *M_Editor->GetCatalog(), *Commands.GetTrigger(), *Ping)
		: FText();
	Check(not Unknown.IsEmpty(), TEXT("the_question_mark_says_when_it_is_skipped"), Unknown.ToString().Replace(TEXT("\n"), TEXT(" ")));
	const FString Problems = ListValueProblems(*M_Editor);
	Check(Problems.IsEmpty(), TEXT("value_test_has_no_problems"), Problems);
}

#endif
