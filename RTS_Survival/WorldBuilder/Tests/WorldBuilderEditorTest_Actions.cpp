// Copyright (C) Bas Blokzijl - All rights reserved.

// Steps of the automatic builder test for strikes, orders, health, planes, the clock, music and marks. The play test looks
// whether they work in a match.

#include "WorldBuilderEditorTestSubsystem.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "Misc/App.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderEditor.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderTriggerCheck.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderUnitRules.h"
#include "RTS_Survival/WorldBuilder/UI/W_WorldBuilder.h"
#include "RTS_Survival/WorldBuilder/UI/W_WorldBuilderTriggers.h"
#include "WorldBuilderEditorTestPlaces.h"

namespace WorldBuilderEditorFieldStepsPrivate
{
	using namespace WorldBuilderEditorTestPlaces;
	using EKind = EWorldBuilderStatementKind;
	using EField = EWorldBuilderField;
	using ERole = EWorldBuilderStatementRole;
	using ESide = EWorldBuilderTriggerSide;
	using FCommands = FWorldBuilderTriggerEditor;

	// The order in which the steps before these made the objectives.
	constexpr int32 Survive = 2;
	// From the end of the list of triggers.
	constexpr int32 Orders = 6;
	constexpr int32 Strike = 5;

	void AddFieldLine(FCommands& Commands, const EKind Kind,
	                  const TFunctionRef<void(FWorldBuilderStatement&)> Change = [](FWorldBuilderStatement&) {})
	{
		Commands.AddStatement(Kind);
		Commands.EditStatement(FText::GetEmpty(), Change);
	}

	void AddFieldTrigger(FCommands& Commands, const TCHAR* const Name)
	{
		constexpr bool bIsFinal = true;
		Commands.AddTrigger();
		Commands.Rename(FString::Printf(TEXT("%s: %s"), FieldTestName, Name), bIsFinal);
	}

	void AddFieldPoints(FCommands& Commands, const int32 Points)
	{
		AddFieldLine(Commands, EKind::ChangeVariable, [Points](FWorldBuilderStatement& Action)
		{
			Action.VariableId = FieldVariable;
			Action.Value = Points;
		});
	}

	int32 FindPointAt(const FWorldBuilderMission& Mission, const FVector2D& Place)
	{
		const FWorldBuilderPoint* const Found = Mission.Points.FindByPredicate([&Place](const FWorldBuilderPoint& Point)
		{
			return Point.Position == Place;
		});
		return Found ? Found->Key : INDEX_NONE;
	}

	/** @return A unit of the enemy, or none. */
	FName FindEnemy(const UWorldBuilderCatalog& Catalog, const EWorldBuilderUnitKind Kind)
	{
		const FWorldBuilderUnitEntry* const Found = Catalog.Units.FindByPredicate([Kind](const FWorldBuilderUnitEntry& Unit)
		{
			return not Unit.bIsForPlayer && WorldBuilderUnitRules::GetKind(Unit.Unit.ToTrainingOption()) == Kind;
		});
		return Found ? Found->Id : NAME_None;
	}

	/** @return A vehicle of the players that can dig in. */
	FName FindDigger(const UWorldBuilderCatalog& Catalog)
	{
		const FWorldBuilderUnitEntry* const Found = Catalog.Units.FindByPredicate([](const FWorldBuilderUnitEntry& Unit)
		{
			return Unit.Unit.Kind != EEnemyPlacementUnitKind::Squad && Unit.Unit.VehicleSubtype == ETankSubtype::Tank_PzIII_J;
		});
		return Found ? Found->Id : NAME_None;
	}

	/** @return What the check says about the triggers of the field test. */
	FString ListFieldProblems(const UWorldBuilderEditor& Editor)
	{
		FString Problems;
		for (const FWorldBuilderTriggerIssue& Found : WorldBuilderTriggerCheck::Find(*Editor.GetDocument(), *Editor.GetCatalog()))
		{
			const FString Text = Found.Issue.Text.ToString();
			Problems += Text.Contains(FieldTestName) ? Text + TEXT(" ") : FString();
		}
		return Problems;
	}
}

void UWorldBuilderEditorTestSubsystem::AddFieldTestSteps()
{
	using namespace WorldBuilderEditorFieldStepsPrivate;
	constexpr bool bPicture = true;
	/** Opens the first line of a kind in one of the triggers, counted from the end of the list. */
	const auto Select = [this](const int32 FromEnd, const ERole Role, const EKind Kind)
	{
		M_Widget->GetTriggerScreen()->ClosePopup();
		const TArray<FWorldBuilderTrigger>& Triggers = M_Editor->GetDocument()->Mission.Triggers;
		FCommands& Commands = M_Editor->GetMission().GetTriggers();
		Commands.SelectTrigger(Triggers[Triggers.Num() - FromEnd].Id);
		const int32 Line = Commands.GetTrigger()->GetStatements(Role).IndexOfByPredicate([Kind](const FWorldBuilderStatement& Each)
		{
			return Each.Kind == Kind;
		});
		Commands.SelectStatement({Role, Line});
	};
	const auto OpenValue = [this, Select](const EKind Kind, const EField Field)
	{
		Select(Orders, ERole::Action, Kind);
		M_Widget->GetTriggerScreen()->OpenValuePicker(Field);
	};
	M_Steps.Add({TEXT("field_forces"), [this] { StepFieldForces(); }, false});
	M_Steps.Add({TEXT("field_test"), [this] { StepFieldTest(); }, false});
	M_Steps.Add({TEXT("12b_strike"), [Select] { Select(Orders, ERole::Action, EKind::CallStrike); }, bPicture});
	// The list is filled, scrolled and drawn in frames of their own, also when no picture is taken.
	M_Steps.Add({TEXT("chosen_line_fills"), [] {}, false});
	M_Steps.Add({TEXT("chosen_line_shows"), [] {}, false});
	M_Steps.Add({TEXT("chosen_line"), [this]
	{
		// Without a picture nothing is drawn, and lines have no place then.
		Check(not FApp::CanEverRender() || M_Widget->GetTriggerScreen()->GetIsChosenLineInView(), TEXT("list_scrolls_to_the_chosen_line"));
	}, false});
	M_Steps.Add({TEXT("12b_strikes"), [OpenValue] { OpenValue(EKind::CallStrike, EField::Strike); }, bPicture});
	M_Steps.Add({TEXT("12b_buildings"), [OpenValue] { OpenValue(EKind::DeliverBuilding, EField::Building); }, bPicture});
	M_Steps.Add({TEXT("12b_mark_icons"), [OpenValue] { OpenValue(EKind::MarkTarget, EField::Icon); }, bPicture});
	M_Steps.Add({TEXT("12b_announcer_lines"), [OpenValue] { OpenValue(EKind::PlayLine, EField::Line); }, bPicture});
	M_Steps.Add({TEXT("12b_countdown"), [Select] { Select(Orders, ERole::Action, EKind::ShowCountdown); }, bPicture});
	M_Steps.Add({TEXT("12b_music"), [Select] { Select(Orders, ERole::Action, EKind::PlayMusic); }, bPicture});
	M_Steps.Add({TEXT("12b_health"), [Select] { Select(Strike, ERole::Event, EKind::TargetWeakened); }, bPicture});
	M_Steps.Add({TEXT("12b_search"), [this, Select]
	{
		Select(Orders, ERole::Action, EKind::PlayMusic);
		StepFieldSearch();
	}, bPicture});
	M_Steps.Add({TEXT("field_test_end"), [this] { StepEndFieldTest(); }, false});
}

void UWorldBuilderEditorTestSubsystem::StepFieldForces()
{
	using namespace WorldBuilderEditorFieldStepsPrivate;
	constexpr int32 Squads = 5;
	FWorldBuilderMissionEditor& Mission = M_Editor->GetMission();
	M_Editor->GetSettings().Tool = EWorldBuilderTool::Enemy;
	M_Editor->ApplySettings();
	// Splinters hurt them. A tank needs a direct hit, which a barrage often does not have.
	const FName Squad = FindEnemy(*M_Editor->GetCatalog(), EWorldBuilderUnitKind::Infantry);
	(void)PlaceGroup(EWorldBuilderGroupType::Guard, StrikePlace);
	Mission.EditSelectedGroup(FText::GetEmpty(), [Squad](FWorldBuilderGroup& Group) { Group.Units = {{Squad, Squads}}; });
	const FWorldBuilderGroup* const Target = Mission.GetSelectedGroup();
	Check(not Squad.IsNone() && Target && Target->GetUnitCount() == Squads, TEXT("target_of_the_strike"), Squad.ToString());

	M_Editor->GetSettings().Tool = EWorldBuilderTool::Points;
	M_Editor->ApplySettings();
	(void)PlacePoint(TEXT("Strike"), StrikePlace);
	(void)PlacePoint(TEXT("Gift"), GiftPlace);
	(void)PlacePoint(TEXT("Dig in here"), DigPlace);
	(void)PlacePoint(TEXT("Camp"), CampPlace);
	(void)PlacePoint(TEXT("Pit"), PitPlace);
	Mission.SetPlacedShape(EWorldBuilderRegionShape::Circle);
	(void)PlacePoint(TEXT("Drop zone"), DropPlace);
	(void)PlacePoint(TEXT("Rally"), RallyPlace);
	(void)PlacePoint(TEXT("Way out"), WayOutPlace);
	Mission.SetPlacedShape(EWorldBuilderRegionShape::None);
	FString Missing;
	for (const FVector2D& Place : {StrikePlace, GiftPlace, DigPlace, CampPlace, PitPlace, DropPlace, RallyPlace, WayOutPlace})
	{
		Missing += FindPointAt(M_Editor->GetDocument()->Mission, Place) == INDEX_NONE ? Place.ToString() + TEXT(" ") : FString();
	}
	Check(Missing.IsEmpty(), TEXT("places_of_the_field_test"), Missing);
	// The trigger screen opens after the step that chooses its tool.
	M_Editor->GetSettings().Tool = EWorldBuilderTool::Triggers;
	M_Editor->ApplySettings();
	Mission.GetTriggers().ReturnToScreen();
}

void UWorldBuilderEditorTestSubsystem::StepFieldTest()
{
	using namespace WorldBuilderEditorFieldStepsPrivate;
	const FWorldBuilderMission& Mission = M_Editor->GetDocument()->Mission;
	FCommands& Commands = M_Editor->GetMission().GetTriggers();
	const FWorldBuilderGroup* const Target = Mission.Groups.FindByPredicate([](const FWorldBuilderGroup& Group)
	{
		return Group.Position == StrikePlace;
	});
	const int32 TargetKey = Target ? Target->Key : INDEX_NONE;
	const int32 Before = Mission.Triggers.Num();
	constexpr bool bIsFinal = true;
	Check(Commands.AddVariable() && Commands.GetVariable()->Id == FieldVariable, TEXT("add_field_variable"));
	Commands.Rename(TEXT("Field test points"), bIsFinal);
	AddFieldOrders(TargetKey);
	AddFieldResults(TargetKey);
	const FString Problems = ListFieldProblems(*M_Editor);
	Check(Mission.Triggers.Num() == Before + Orders && Problems.IsEmpty(), TEXT("field_test_has_no_problems"), Problems);
}

void UWorldBuilderEditorTestSubsystem::AddFieldOrders(const int32 Target)
{
	using namespace WorldBuilderEditorFieldStepsPrivate;
	const FWorldBuilderMission& Mission = M_Editor->GetDocument()->Mission;
	const UWorldBuilderCatalog& Catalog = *M_Editor->GetCatalog();
	FCommands& Commands = M_Editor->GetMission().GetTriggers();
	const auto At = [&Mission](const FVector2D& Place)
	{
		return [Key = FindPointAt(Mission, Place)](FWorldBuilderStatement& Action) { Action.PointKey = Key; };
	};
	const auto Create = [&Commands, &At](const FName Unit, const ESide Side, const FVector2D& Place)
	{
		AddFieldLine(Commands, EKind::CreateUnits, [Unit, Side, &Place, &At](FWorldBuilderStatement& Action)
		{
			At(Place)(Action);
			Action.UnitId = Unit;
			Action.Side = Side;
			Action.Number = 1;
		});
	};
	const auto SetBlocked = [](FWorldBuilderStatement& Action) { Action.UnitKind = EWorldBuilderUnitKind::Aircraft; };
	AddFieldTrigger(Commands, TEXT("orders"));
	AddFieldLine(Commands, EKind::TimePassed, [](FWorldBuilderStatement& Event) { Event.Minutes = 0.f; });
	AddFieldLine(Commands, EKind::ShowCountdown, [](FWorldBuilderStatement& Action)
	{
		Action.Text = TEXT("Until the planes are home");
		Action.Seconds = 60.f;
	});
	AddFieldLine(Commands, EKind::PlayMusic);
	AddFieldLine(Commands, EKind::BlockUnits, SetBlocked);
	AddFieldLine(Commands, EKind::MarkTarget, [Target](FWorldBuilderStatement& Action) { Action.TargetKey = Target; });
	AddFieldLine(Commands, EKind::ShowRoute);
	AddFieldLine(Commands, EKind::ShowReinforcements, At(DropPlace));
	AddFieldLine(Commands, EKind::PlayLine, [](FWorldBuilderStatement& Action) { Action.Line = EWorldBuilderTriggerLine::NewBuilding; });
	AddFieldLine(Commands, EKind::AddObjectiveTime, [](FWorldBuilderStatement& Action)
	{
		Action.Objective = Survive;
		// Short: the triggers after it still have to happen in the test.
		Action.Seconds = 5.f;
	});
	Create(FindDigger(Catalog), ESide::Players, DigPlace);
	const auto IsAboutCreated = [](FWorldBuilderStatement& Action) { Action.TargetKey = WorldBuilderFields::JustCreated; };
	AddFieldLine(Commands, EKind::OrderDigIn, IsAboutCreated);
	Create(FindEnemy(Catalog, EWorldBuilderUnitKind::LightTanks), ESide::Enemy, CampPlace);
	AddFieldLine(Commands, EKind::OrderRetreat, [&IsAboutCreated, &At](FWorldBuilderStatement& Action)
	{
		IsAboutCreated(Action);
		At(RallyPlace)(Action);
	});
	AddFieldLine(Commands, EKind::FlyInUnits, At(DropPlace));
	AddFieldLine(Commands, EKind::DeliverBuilding, [&At](FWorldBuilderStatement& Action)
	{
		At(GiftPlace)(Action);
		Action.Building = EWorldBuilderBuilding::Barracks;
	});
	AddFieldLine(Commands, EKind::CallStrike, [&At](FWorldBuilderStatement& Action)
	{
		At(StrikePlace)(Action);
		Action.Strike = EWorldBuilderStrike::Barrage;
	});
	// This one has to leave its pit again.
	Create(FindDigger(Catalog), ESide::Players, PitPlace);
	AddFieldLine(Commands, EKind::OrderDigIn, IsAboutCreated);
	AddFieldLine(Commands, EKind::Wait, [](FWorldBuilderStatement& Action) { Action.Seconds = 8.f; });
	AddFieldLine(Commands, EKind::OrderRetreat, [&IsAboutCreated, &At](FWorldBuilderStatement& Action)
	{
		IsAboutCreated(Action);
		At(WayOutPlace)(Action);
	});
}

void UWorldBuilderEditorTestSubsystem::AddFieldResults(const int32 Target)
{
	using namespace WorldBuilderEditorFieldStepsPrivate;
	const FWorldBuilderMission& Mission = M_Editor->GetDocument()->Mission;
	const UWorldBuilderCatalog& Catalog = *M_Editor->GetCatalog();
	FCommands& Commands = M_Editor->GetMission().GetTriggers();
	const auto IsHurt = [Target](FWorldBuilderStatement& Statement)
	{
		constexpr int32 Whole = 100;
		Statement.TargetKey = Target;
		Statement.Percent = Whole;
	};
	const auto IsEntered = [&Mission](const FVector2D& Place, const ESide Side)
	{
		return [Key = FindPointAt(Mission, Place), Side](FWorldBuilderStatement& Event)
		{
			Event.PointKey = Key;
			Event.Side = Side;
		};
	};
	AddFieldTrigger(Commands, TEXT("the strike hits"));
	AddFieldLine(Commands, EKind::TargetWeakened, IsHurt);
	AddFieldLine(Commands, EKind::TargetIsWeakened, IsHurt);
	AddFieldPoints(Commands, PointsForStrike);
	AddFieldLine(Commands, EKind::UnmarkTarget, [Target](FWorldBuilderStatement& Action) { Action.TargetKey = Target; });

	AddFieldTrigger(Commands, TEXT("they are back"));
	AddFieldLine(Commands, EKind::UnitsEnter, IsEntered(RallyPlace, ESide::Enemy));
	AddFieldPoints(Commands, PointsForRetreat);

	AddFieldTrigger(Commands, TEXT("the planes were here"));
	AddFieldLine(Commands, EKind::UnitsEnter, IsEntered(DropPlace, ESide::Players));
	AddFieldPoints(Commands, PointsForPlanes);

	AddFieldTrigger(Commands, TEXT("out of the pit"));
	AddFieldLine(Commands, EKind::UnitsEnter, IsEntered(WayOutPlace, ESide::Players));
	AddFieldPoints(Commands, PointsForPit);

	AddFieldTrigger(Commands, TEXT("half time"));
	AddFieldLine(Commands, EKind::TimePassed, [](FWorldBuilderStatement& Event) { Event.Minutes = 0.5f; });
	AddFieldLine(Commands, EKind::SideHasUnits, [](FWorldBuilderStatement& Condition)
	{
		Condition.Side = ESide::Enemy;
		Condition.Compare = EWorldBuilderCompare::AtLeast;
		Condition.Number = 1;
	});
	AddFieldLine(Commands, EKind::SideHasKind, [&Catalog](FWorldBuilderStatement& Condition)
	{
		Condition.UnitId = FindDigger(Catalog);
		Condition.Side = ESide::Players;
		Condition.Compare = EWorldBuilderCompare::AtLeast;
		Condition.Number = 1;
	});
	AddFieldPoints(Commands, PointsForUnits);
	AddFieldLine(Commands, EKind::HideCountdown);
	AddFieldLine(Commands, EKind::StopMusic);
	AddFieldLine(Commands, EKind::AllowUnits, [](FWorldBuilderStatement& Action) { Action.UnitKind = EWorldBuilderUnitKind::Aircraft; });
	AddFieldLine(Commands, EKind::BlockUnits, [](FWorldBuilderStatement& Action) { Action.UnitKind = EWorldBuilderUnitKind::TeamWeapons; });
}

void UWorldBuilderEditorTestSubsystem::StepFieldSearch()
{
	using namespace WorldBuilderEditorFieldStepsPrivate;
	UW_WorldBuilderTriggers* const Screen = M_Widget->GetTriggerScreen();
	const FWorldBuilderTrigger& Trigger = *M_Editor->GetMission().GetTriggers().GetTrigger();
	const FWorldBuilderTrigger Before = Trigger;
	Screen->OpenStatementPicker(ERole::Action);
	Screen->SearchPicker(TEXT("paratroopers"));
	Screen->MovePicker(1);
	Screen->ConfirmPicker();
	const FWorldBuilderStatement* const Added = M_Editor->GetMission().GetTriggers().GetStatement();
	Check(Added && Added->Kind == EKind::FlyInUnits && Trigger.Actions.Num() == Before.Actions.Num() + 1,
	      TEXT("search_finds_other_words"));
	M_Editor->Undo();
	Check(Trigger == Before, TEXT("undo_found_action"));
	// The picture shows what the new category words find.
	Screen->OpenStatementPicker(ERole::Action);
	Screen->SearchPicker(TEXT("plane"));
}

void UWorldBuilderEditorTestSubsystem::StepEndFieldTest()
{
	using namespace WorldBuilderEditorFieldStepsPrivate;
	const TArray<FWorldBuilderTrigger>& Triggers = M_Editor->GetDocument()->Mission.Triggers;
	FCommands& Commands = M_Editor->GetMission().GetTriggers();
	M_Widget->GetTriggerScreen()->ClosePopup();
	// The base comes in a later step, so only now: until then the check has advice about these. They keep its settings.
	Commands.SelectTrigger(Triggers.Last().Id);
	AddFieldLine(Commands, EKind::SetEnemyIncome, [](FWorldBuilderStatement& Action) { Action.Percent = 150; });
	AddFieldLine(Commands, EKind::SetEnemyArmyLimit);
	Check(not ListFieldProblems(*M_Editor).IsEmpty(), TEXT("income_without_a_base_is_a_problem"));
	M_Widget->CloseTriggerScreen();
	M_Editor->GetSettings().Tool = EWorldBuilderTool::Objectives;
	M_Editor->ApplySettings();
}

#endif
