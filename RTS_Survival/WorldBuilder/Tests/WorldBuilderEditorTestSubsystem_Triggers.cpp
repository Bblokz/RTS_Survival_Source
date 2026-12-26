// Copyright (C) Bas Blokzijl - All rights reserved.

// The trigger editor in the automatic test of the builder. The play test and the co-op test play these triggers.

#include "WorldBuilderEditorTestSubsystem.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "RTS_Survival/WorldBuilder/Document/WorldBuilderStatementTable.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderVariableText.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderEditor.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderValidation.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderTerrain.h"
#include "RTS_Survival/WorldBuilder/UI/W_WorldBuilder.h"
#include "RTS_Survival/WorldBuilder/UI/W_WorldBuilderTriggers.h"
#include "WorldBuilderEditorTestPlaces.h"

namespace WorldBuilderEditorTriggerStepsPrivate
{
	using EKind = EWorldBuilderStatementKind;
	using EField = EWorldBuilderField;
	using ERole = EWorldBuilderStatementRole;

	// The order in which the steps before these made the objectives.
	constexpr int32 Survive = 2;
	constexpr int32 Reach = 4;
	constexpr int32 Hold = 5;

	TArray<FWorldBuilderIssue> ListIssues(const UWorldBuilderEditor& Editor)
	{
		return WorldBuilderValidation::Check(*Editor.GetDocument(), *Editor.GetTerrain(), *Editor.GetCatalog(),
		                                     [&Editor](const FName Id) { return Editor.GetObjectRadius(Id); });
	}

	bool GetHasNoError(const UWorldBuilderEditor& Editor)
	{
		return not ListIssues(Editor).ContainsByPredicate([](const FWorldBuilderIssue& Issue) { return Issue.bIsError; });
	}

	/** Adds a line to the chosen trigger and fills it in. */
	void AddLine(FWorldBuilderTriggerEditor& Commands, const EKind Kind, const TFunctionRef<void(FWorldBuilderStatement&)> Change)
	{
		Commands.AddStatement(Kind);
		Commands.EditStatement(FText::GetEmpty(), Change);
	}
}

void UWorldBuilderEditorTestSubsystem::AddTriggerSteps()
{
	using namespace WorldBuilderEditorTriggerStepsPrivate;
	constexpr bool bPicture = true;
	const auto Triggers = [this]() -> FWorldBuilderTriggerEditor& { return M_Editor->GetMission().GetTriggers(); };
	const auto Select = [this, Triggers](const int32 Index, const ERole Role, const int32 Line)
	{
		M_Widget->GetTriggerScreen()->ClosePopup();
		Triggers().SelectTrigger(M_Editor->GetDocument()->Mission.Triggers[Index].Id);
		Triggers().SelectStatement({Role, Line});
	};
	constexpr int32 MessageLine = 2;
	constexpr int32 LastTrigger = 4;
	M_Steps.Add({TEXT("15c_triggers"), [this] { StepTriggers(); }, bPicture});
	M_Steps.Add({TEXT("trigger_screen"), [this] { StepTriggerScreen(); }, false});
	M_Steps.Add({TEXT("15d_trigger_message"), [Select] { Select(0, ERole::Action, MessageLine); }, bPicture});
	M_Steps.Add({TEXT("15e_trigger_picker"), [this]
	{
		constexpr int32 LinesDown = 4;
		M_Widget->GetTriggerScreen()->OpenStatementPicker(ERole::Action);
		M_Widget->GetTriggerScreen()->MovePicker(LinesDown);
	}, bPicture});
	M_Steps.Add({TEXT("15e2_trigger_values"), [this, Select]
	{
		Select(0, ERole::Action, 0);
		M_Widget->GetTriggerScreen()->OpenValuePicker(EField::Force);
	}, bPicture});
	M_Steps.Add({TEXT("15e3_trigger_menu"), [this, Select]
	{
		const FVector2D Corner(700.0, 260.0);
		Select(LastTrigger, ERole::Action, 1);
		M_Widget->GetTriggerScreen()->OpenMenu(Corner);
	}, bPicture});
	M_Steps.Add({TEXT("15e4_trigger_templates"), [this, Select]
	{
		Select(LastTrigger, ERole::Condition, INDEX_NONE);
		M_Widget->GetTriggerScreen()->OpenTemplatePicker();
	}, bPicture});
	M_Steps.Add({TEXT("15e5_trigger_on_map"), [this, Triggers, Select]
	{
		Select(LastTrigger, ERole::Action, 0);
		Triggers().StartPick(EField::Place);
		LookAt(WorldBuilderEditorTestPlaces::BoxPlace);
	}, bPicture});
	M_Steps.Add({TEXT("trigger_return"), [Triggers] { Triggers().ReturnToScreen(); }, false});
	AddTriggerPanelSteps();
	M_Steps.Add({TEXT("trigger_rules"), [this] { StepTriggerRules(); }, false});
}

void UWorldBuilderEditorTestSubsystem::PickForTrigger(const EWorldBuilderField Field, const FVector2D& Position)
{
	FWorldBuilderTriggerEditor& Commands = M_Editor->GetMission().GetTriggers();
	// Whatever a new line starts with, the click has to find the right thing.
	Commands.EditStatement(FText::GetEmpty(), [Field](FWorldBuilderStatement& Statement) { Statement.SetKey(Field, INDEX_NONE); });
	Commands.StartPick(Field);
	Stroke(Position, Position);
	const FWorldBuilderStatement* const Statement = Commands.GetStatement();
	Check(Statement && Statement->GetKey(Field) != INDEX_NONE && Commands.GetView() == EWorldBuilderTriggerView::Screen,
	      TEXT("click_chooses_value_of_trigger"), FString::FromInt(static_cast<int32>(Field)));
}

void UWorldBuilderEditorTestSubsystem::StepTriggers()
{
	using namespace WorldBuilderEditorTriggerStepsPrivate;
	M_Editor->GetSettings().Tool = EWorldBuilderTool::Triggers;
	M_Editor->ApplySettings();
	FWorldBuilderTriggerEditor& Commands = M_Editor->GetMission().GetTriggers();
	const FWorldBuilderMission& Mission = M_Editor->GetDocument()->Mission;
	Commands.AddTrigger();
	Check(Mission.Triggers.Num() == 1 && not GetHasNoError(*M_Editor), TEXT("empty_trigger_is_a_problem"));
	AddOpeningTrigger();
	AddTriggersOfObjectives();
	Check(GetHasNoError(*M_Editor), TEXT("triggers_of_objectives_can_play"));
	AddRepeatingTrigger();
	const TArray<FWorldBuilderIssue> Issues = ListIssues(*M_Editor);
	Check(Mission.Triggers.Num() == 5 && WorldBuilderValidation::GetCanPlay(Issues), TEXT("mission_with_triggers_can_play"),
	      Issues.IsEmpty() ? FString() : Issues[0].Text.ToString());
	Check(Mission.Triggers[3].Events[0].PointKey == Mission.Objectives[Reach].PointKey, TEXT("click_chooses_region_of_trigger"));
	Commands.SelectTrigger(Mission.Triggers[0].Id);
}

void UWorldBuilderEditorTestSubsystem::AddOpeningTrigger()
{
	using namespace WorldBuilderEditorTriggerStepsPrivate;
	using namespace WorldBuilderEditorTestPlaces;
	FWorldBuilderTriggerEditor& Commands = M_Editor->GetMission().GetTriggers();
	const int32 Depot = M_Editor->GetDocument()->Mission.Objectives[Reach].PointKey;
	constexpr bool bIsFinal = true;
	Commands.Rename(TEXT("The first orders"), bIsFinal);
	AddLine(Commands, EKind::TimePassed, [](FWorldBuilderStatement& Event) { Event.Minutes = 0.f; });
	Commands.AddStatement(EKind::SendForce);
	PickForTrigger(EField::Force, LandingPlace);
	Commands.AddStatement(EKind::SendForce);
	PickForTrigger(EField::Force, ReliefPlace);
	AddLine(Commands, EKind::ShowMessage, [](FWorldBuilderStatement& Action)
	{
		Action.Text = TEXT("Hold the line until the relief arrives.");
	});
	AddLine(Commands, EKind::GiveResource, [](FWorldBuilderStatement& Action) { Action.Amount = 300; });
	AddLine(Commands, EKind::RevealRegion, [Depot](FWorldBuilderStatement& Action) { Action.PointKey = Depot; });
}

void UWorldBuilderEditorTestSubsystem::AddTriggersOfObjectives()
{
	using namespace WorldBuilderEditorTriggerStepsPrivate;
	using namespace WorldBuilderEditorTestPlaces;
	FWorldBuilderTriggerEditor& Commands = M_Editor->GetMission().GetTriggers();
	constexpr bool bIsFinal = true;
	const auto SetObjective = [](const int32 Objective)
	{
		return [Objective](FWorldBuilderStatement& Statement) { Statement.Objective = Objective; };
	};
	Commands.AddTrigger();
	Commands.Rename(TEXT("On to the depot"), bIsFinal);
	AddLine(Commands, EKind::ObjectiveCompleted, SetObjective(Survive));
	AddLine(Commands, EKind::StartObjective, SetObjective(Reach));

	Commands.AddTrigger();
	Commands.Rename(TEXT("The barracks falls"), bIsFinal);
	Commands.AddStatement(EKind::TargetDestroyed);
	PickForTrigger(EField::Target, BuildingPlace);
	AddLine(Commands, EKind::StartObjective, SetObjective(Hold));
	AddLine(Commands, EKind::ShowMessage, [](FWorldBuilderStatement& Action)
	{
		Action.Text = TEXT("Their barracks is gone. Take the crossroads.");
		Action.Speaker = ERTSPortraitTypes::GermanTigerLoader;
	});

	Commands.AddTrigger();
	Commands.Rename(TEXT("Loot in the depot"), bIsFinal);
	Commands.AddStatement(EKind::UnitsEnter);
	PickForTrigger(EField::Region, BoxPlace);
	AddLine(Commands, EKind::ObjectiveIsDone, SetObjective(Survive));
	AddLine(Commands, EKind::GiveResource, [](FWorldBuilderStatement& Action)
	{
		Action.Resource = EWorldBuilderTriggerResource::Metal;
		Action.Amount = 200;
	});
}

void UWorldBuilderEditorTestSubsystem::AddRepeatingTrigger()
{
	using namespace WorldBuilderEditorTriggerStepsPrivate;
	using namespace WorldBuilderEditorTestPlaces;
	FWorldBuilderTriggerEditor& Commands = M_Editor->GetMission().GetTriggers();
	constexpr bool bIsFinal = true;
	Commands.SelectNothing();
	Commands.AddFolder();
	Commands.Rename(TEXT("Supplies"), bIsFinal);
	Commands.AddTrigger();
	Commands.EditTrigger(FText::GetEmpty(), [](FWorldBuilderTrigger& Trigger)
	{
		Trigger.Name = TEXT("Parts while the barracks stands");
		Trigger.Comment = TEXT("Stops when the player destroys the barracks.");
		Trigger.MaxRuns = WorldBuilderTriggerLimits::NoMaxRuns;
	});
	AddLine(Commands, EKind::EveryMinutes, [](FWorldBuilderStatement& Event) { Event.Minutes = WorldBuilderMissionLimits::MinIntervalMinutes; });
	Commands.AddStatement(EKind::TargetIsAlive);
	PickForTrigger(EField::Target, BuildingPlace);
	Commands.AddStatement(EKind::PingPlace);
	PickForTrigger(EField::Place, BoxPlace);
	AddLine(Commands, EKind::Wait, [](FWorldBuilderStatement& Action) { Action.Seconds = 5.f; });
	AddLine(Commands, EKind::GiveResource, [](FWorldBuilderStatement& Action)
	{
		Action.Resource = EWorldBuilderTriggerResource::VehicleParts;
		Action.Amount = 50;
	});
}

void UWorldBuilderEditorTestSubsystem::StepTriggerScreen()
{
	using namespace WorldBuilderEditorTriggerStepsPrivate;
	UW_WorldBuilderTriggers* const Screen = M_Widget->GetTriggerScreen();
	Check(IsValid(Screen), TEXT("trigger_screen_opens"));
	if (not IsValid(Screen))
	{
		return;
	}
	const FWorldBuilderMission& Now = M_Editor->GetDocument()->Mission;
	const FWorldBuilderMission Before = Now;
	Screen->OpenStatementPicker(ERole::Action);
	const int32 All = Screen->GetPicker().Rows.Num();
	const FText Wanted = WorldBuilderStatements::Get(EKind::LoseMatch).Name;
	Screen->SearchPicker(Wanted.ToString());
	Screen->MovePicker(1);
	Screen->ConfirmPicker();
	Check(All > 0 && Now.Triggers[0].Actions.Last().Kind == EKind::LoseMatch && not Screen->GetIsPopupOpen(),
	      TEXT("picker_adds_what_it_finds"), FString::FromInt(All));
	M_Editor->Undo();
	Check(Now == Before, TEXT("undo_add_action"));
}

void UWorldBuilderEditorTestSubsystem::StepTriggerRules()
{
	using namespace WorldBuilderEditorTriggerStepsPrivate;
	FWorldBuilderMissionEditor& Mission = M_Editor->GetMission();
	FWorldBuilderTriggerEditor& Commands = Mission.GetTriggers();
	const FWorldBuilderMission& Now = M_Editor->GetDocument()->Mission;
	const FWorldBuilderMission Before = Now;
	Commands.SelectTrigger(Now.Triggers[1].Id);
	Commands.SelectStatement({ERole::Event, 0});
	Commands.EditStatement(FText::GetEmpty(), [](FWorldBuilderStatement& Event) { Event.Objective = Reach; });
	Check(not GetHasNoError(*M_Editor), TEXT("trigger_that_waits_for_itself_is_a_problem"));
	M_Editor->Undo();
	Check(Now == Before, TEXT("undo_edit_trigger"));
	Mission.RemoveObjective(0);
	Check(Now.Triggers[1].Events[0].Objective == Survive - 1 && Now.Triggers[2].Actions[0].Objective == Hold - 1
	      && Now.Triggers[3].Conditions[0].Objective == Survive - 1, TEXT("triggers_keep_their_objectives"));
	M_Editor->Undo();
	Commands.SelectTrigger(Now.Triggers[0].Id);
	Commands.DeleteSelected();
	Check(Now.Triggers.Num() == Before.Triggers.Num() - 1, TEXT("remove_trigger"));
	M_Editor->Undo();
	Check(Now == Before, TEXT("undo_remove_trigger"));
	M_Widget->CloseTriggerScreen();
	Check(M_Editor->GetSettings().Tool == EWorldBuilderTool::Objectives, TEXT("closing_the_triggers_returns_to_the_tool_before"));
}

void UWorldBuilderEditorTestSubsystem::AddCoopTriggers()
{
	using namespace WorldBuilderEditorTriggerStepsPrivate;
	const EWorldBuilderTool OldTool = M_Editor->GetSettings().Tool;
	M_Editor->GetSettings().Tool = EWorldBuilderTool::Triggers;
	M_Editor->ApplySettings();
	FWorldBuilderTriggerEditor& Commands = M_Editor->GetMission().GetTriggers();
	constexpr int32 Players = 2;
	constexpr bool bIsFinal = true;
	Commands.AddVariable();
	Commands.SetVariableStart(Players, bIsFinal);
	Commands.AddVariable(EWorldBuilderVariableType::Timer);
	const int32 Timer = Commands.GetVariable() ? Commands.GetVariable()->Id : INDEX_NONE;
	M_Editor->GetSettings().Tool = EWorldBuilderTool::Points;
	M_Editor->ApplySettings();
	const int32 Crates = PlacePoint(TEXT("Supplies"), WorldBuilderEditorTestPlaces::CoopCratePlace);
	M_Editor->GetSettings().Tool = EWorldBuilderTool::Triggers;
	M_Editor->ApplySettings();
	const FString Value = WorldBuilderVariableTexts::MakeMark(M_Editor->GetDocument()->Mission.Variables[0].Id);
	Commands.AddTrigger();
	AddLine(Commands, EKind::TimePassed, [](FWorldBuilderStatement& Event) { Event.Minutes = 0.f; });
	// The second objective of the co-op map is the one to survive.
	AddLine(Commands, EKind::StartObjective, [](FWorldBuilderStatement& Action) { Action.Objective = 1; });
	AddLine(Commands, EKind::GiveResource, [](FWorldBuilderStatement& Action) { Action.Amount = 200; });
	// Only the host knows the number, so the message of the guest shows whether it comes along.
	AddLine(Commands, EKind::ShowMessage, [&Value](FWorldBuilderStatement& Action)
	{
		Action.Text = TEXT("Stand together until the relief arrives. Commanders: ") + Value;
	});
	// Both PCs must have the clock, the music and the icon; the clock runs longer than the test.
	AddLine(Commands, EKind::ShowCountdown, [](FWorldBuilderStatement& Action)
	{
		Action.Text = TEXT("Until dawn");
		Action.Seconds = 600.f;
	});
	AddLine(Commands, EKind::StartTimer, [Timer](FWorldBuilderStatement& Action)
	{
		Action.VariableId = Timer;
		Action.Seconds = 600.f;
	});
	AddLine(Commands, EKind::ShowTimer, [Timer](FWorldBuilderStatement& Action)
	{
		Action.VariableId = Timer;
		Action.Text = TEXT("The relief");
	});
	Commands.AddStatement(EKind::PlayMusic);
	AddLine(Commands, EKind::DropCrate, [Crates](FWorldBuilderStatement& Action)
	{
		Action.PointKey = Crates;
		Action.Side = EWorldBuilderTriggerSide::Players;
	});
	AddLine(Commands, EKind::SetEndText, [](FWorldBuilderStatement& Action) { Action.Text = WorldBuilderEditorTestPlaces::EndWords; });
	Commands.AddStatement(EKind::MarkTarget);
	PickForTrigger(EField::Target, WorldBuilderEditorTestPlaces::BuildingPlace);
	Commands.AddTrigger();
	Commands.AddStatement(EKind::TargetDestroyed);
	PickForTrigger(EField::Target, WorldBuilderEditorTestPlaces::BuildingPlace);
	AddLine(Commands, EKind::ShowMessage, [](FWorldBuilderStatement& Action) { Action.Text = TEXT("Well done."); });
	// The picture of this step shows the map.
	M_Editor->GetSettings().Tool = OldTool;
	M_Editor->ApplySettings();
}

#endif
