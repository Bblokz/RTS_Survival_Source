// Copyright (C) Bas Blokzijl - All rights reserved.

// Steps of the automatic builder test for events about any unit and about what a player does, made with the commands of the
// screen. The play test lets all of them happen.

#include "WorldBuilderEditorTestSubsystem.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderOwnIds.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderEditor.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderTriggerCheck.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderUnitRules.h"
#include "RTS_Survival/WorldBuilder/UI/W_WorldBuilder.h"
#include "RTS_Survival/WorldBuilder/UI/W_WorldBuilderTriggers.h"
#include "WorldBuilderEditorTestPlaces.h"

namespace WorldBuilderEditorEventStepsPrivate
{
	using namespace WorldBuilderEditorTestPlaces;
	using EKind = EWorldBuilderStatementKind;
	using EField = EWorldBuilderField;
	using ERole = EWorldBuilderStatementRole;
	using ESide = EWorldBuilderTriggerSide;
	using EUnits = EWorldBuilderUnitKind;
	using FCommands = FWorldBuilderTriggerEditor;
	using FEventChange = TFunctionRef<void(FWorldBuilderStatement&)>;

	void AddEventLine(FCommands& Commands, const EKind Kind, const FEventChange Change)
	{
		Commands.AddStatement(Kind);
		Commands.EditStatement(FText::GetEmpty(), Change);
	}

	void AddEventTrigger(FCommands& Commands, const TCHAR* const Name)
	{
		constexpr bool bIsFinal = true;
		Commands.AddTrigger();
		Commands.Rename(FString::Printf(TEXT("%s: %s"), EventTestName, Name), bIsFinal);
	}

	void RunWithoutEnd(FCommands& Commands)
	{
		Commands.EditTrigger(FText::GetEmpty(), [](FWorldBuilderTrigger& Trigger) { Trigger.MaxRuns = WorldBuilderTriggerLimits::NoMaxRuns; });
	}

	/** Units of one type for a side, at a point that is on the map already. @return What the lines below name them by. */
	int32 CreateForEvent(FCommands& Commands, const UWorldBuilderCatalog& Catalog, const ESide Side, const EUnits Kind, const int32 PointKey)
	{
		const FWorldBuilderUnitEntry* const Unit = Catalog.Units.FindByPredicate([Side, Kind](const FWorldBuilderUnitEntry& Each)
		{
			return Each.bIsForPlayer == (Side != ESide::Enemy) && WorldBuilderUnitRules::GetKind(Each.Unit.ToTrainingOption()) == Kind;
		});
		AddEventLine(Commands, EKind::CreateUnits, [&](FWorldBuilderStatement& Action)
		{
			Action.PointKey = PointKey;
			Action.Side = Side;
			Action.UnitId = Unit ? Unit->Id : NAME_None;
			Action.Number = 1;
		});
		const FWorldBuilderTrigger& Trigger = *Commands.GetTrigger();
		return WorldBuilderFields::GetKeyOfMade(WorldBuilderOwnIds::Get(Trigger, Trigger.Actions.Last()));
	}

	void DestroyMade(FCommands& Commands, const int32 Made)
	{
		AddEventLine(Commands, EKind::DestroyTarget, [Made](FWorldBuilderStatement& Action) { Action.TargetKey = Made; });
	}

	FString ListEventProblems(const UWorldBuilderEditor& Editor)
	{
		FString Problems;
		for (const FWorldBuilderTriggerIssue& Found : WorldBuilderTriggerCheck::Find(*Editor.GetDocument(), *Editor.GetCatalog()))
		{
			const FString Text = Found.Issue.Text.ToString();
			Problems += Text.Contains(EventTestName) ? Text + TEXT(" ") : FString();
		}
		return Problems;
	}
}

void UWorldBuilderEditorTestSubsystem::AddEventSteps()
{
	using namespace WorldBuilderEditorEventStepsPrivate;
	constexpr bool bPicture = true;
	const auto Select = [this](const TCHAR* const Name, const ERole Role)
	{
		M_Widget->GetTriggerScreen()->ClosePopup();
		FCommands& Commands = M_Editor->GetMission().GetTriggers();
		for (const FWorldBuilderTrigger& Trigger : M_Editor->GetDocument()->Mission.Triggers)
		{
			if (Trigger.Name == FString::Printf(TEXT("%s: %s"), EventTestName, Name))
			{
				Commands.SelectTrigger(Trigger.Id);
				Commands.SelectStatement({Role, 0});
			}
		}
	};
	const auto Search = [this](const ERole Role, const TCHAR* const Words)
	{
		M_Widget->GetTriggerScreen()->OpenStatementPicker(Role);
		M_Widget->GetTriggerScreen()->SearchPicker(Words);
	};
	M_Steps.Add({TEXT("event_test"), [this] { StepEventTriggers(); }, false});
	M_Steps.Add({TEXT("12j_any_unit_is_lost"), [Select] { Select(EventLost, ERole::Event); }, bPicture});
	M_Steps.Add({TEXT("12j_unit_matches"), [Select] { Select(EventLost, ERole::Condition); }, bPicture});
	M_Steps.Add({TEXT("12j_enters"), [Select] { Select(EventEnters, ERole::Event); }, bPicture});
	M_Steps.Add({TEXT("12j_built"), [Select] { Select(EventBuilt, ERole::Event); }, bPicture});
	M_Steps.Add({TEXT("12j_researched"), [Select] { Select(EventResearched, ERole::Event); }, bPicture});
	M_Steps.Add({TEXT("12j_any_unit_events"), [Search] { Search(ERole::Event, TEXT("any unit")); }, bPicture});
	M_Steps.Add({TEXT("12j_all_events"), [Search] { Search(ERole::Event, TEXT("")); }, bPicture});
	M_Steps.Add({TEXT("event_end"), [this]
	{
		M_Widget->GetTriggerScreen()->ClosePopup();
		M_Widget->CloseTriggerScreen();
		M_Editor->GetSettings().Tool = EWorldBuilderTool::Objectives;
		M_Editor->ApplySettings();
	}, false});
}

void UWorldBuilderEditorTestSubsystem::StepEventTriggers()
{
	using namespace WorldBuilderEditorEventStepsPrivate;
	using EType = EWorldBuilderSearchType;
	constexpr float SecondsOnMap = 6.f;
	FWorldBuilderToolSettings& Settings = M_Editor->GetSettings();
	Settings.Tool = EWorldBuilderTool::Points;
	M_Editor->ApplySettings();
	const int32 SquadPoint = PlacePoint(TEXT("Scavengers"), EventSquadPlace);
	M_Editor->GetMission().SetPlacedShape(EWorldBuilderRegionShape::Circle);
	const int32 Region = PlacePoint(TEXT("Range"), EventPlace);
	M_Editor->GetMission().SetPlacedShape(EWorldBuilderRegionShape::None);
	Settings.Tool = EWorldBuilderTool::Triggers;
	M_Editor->ApplySettings();
	M_Editor->GetMission().GetTriggers().ReturnToScreen();
	FCommands& Commands = M_Editor->GetMission().GetTriggers();
	const UWorldBuilderCatalog& Catalog = *M_Editor->GetCatalog();
	Commands.AddVariable(EWorldBuilderVariableType::Number);
	const int32 Variable = Commands.GetVariable() ? Commands.GetVariable()->Id : INDEX_NONE;
	const auto Add = [&Commands, Variable](const TCHAR* const Name, const EKind Event, const FEventChange Change)
	{
		AddEventTrigger(Commands, Name);
		RunWithoutEnd(Commands);
		AddEventLine(Commands, Event, Change);
		AddEventLine(Commands, EKind::ChangeVariable, [Variable](FWorldBuilderStatement& Line)
		{
			Line.VariableId = Variable;
			Line.Value = 1;
		});
	};

	AddEventTrigger(Commands, EventTargets);
	AddEventLine(Commands, EKind::TimePassed, [](FWorldBuilderStatement& Event) { Event.Minutes = 0.05f; });
	const int32 Tank = CreateForEvent(Commands, Catalog, ESide::Enemy, EUnits::LightTanks, Region);
	const int32 Squad = CreateForEvent(Commands, Catalog, ESide::Enemy, EUnits::Infantry, Region);
	(void)CreateForEvent(Commands, Catalog, ESide::Players, EUnits::Infantry, SquadPoint);
	AddEventLine(Commands, EKind::Wait, [](FWorldBuilderStatement& Action) { Action.Seconds = SecondsOnMap; });
	DestroyMade(Commands, Tank);
	DestroyMade(Commands, Squad);

	Add(EventLost, EKind::AnyLost, [Region](FWorldBuilderStatement& Event)
	{
		Event.Place.Side = ESide::Enemy;
		Event.Place.Type = EType::Tanks;
		Event.Place.RegionKey = Region;
	});
	AddEventLine(Commands, EKind::UnitFits, [](FWorldBuilderStatement& Condition)
	{
		Condition.TargetKey = WorldBuilderFields::Cause;
		Condition.Place.Side = ESide::Enemy;
		Condition.Place.Type = EType::LightTanks;
	});
	Add(EventEnters, EKind::AnyEnters, [Region](FWorldBuilderStatement& Event)
	{
		Event.PointKey = Region;
		Event.Place.Side = ESide::Enemy;
	});
	Add(EventAttacked, EKind::AnyAttacked, [](FWorldBuilderStatement& Event) { Event.Place.Side = ESide::Everybody; });
	Add(EventBuilt, EKind::BuildingBuilt, [](FWorldBuilderStatement& Event) { Event.BuiltKind = EWorldBuilderBuiltKind::BaseBuilding; });
	Add(EventTrained, EKind::UnitTrained, [](FWorldBuilderStatement& Event) { Event.Stage = EWorldBuilderStage::Finished; });
	Add(EventStarted, EKind::UnitTrained, [](FWorldBuilderStatement& Event) { Event.Stage = EWorldBuilderStage::Started; });
	Add(EventResearched, EKind::TechResearched, [](FWorldBuilderStatement& Event) { Event.Stage = EWorldBuilderStage::Finished; });
	Add(EventScavenged, EKind::Scavenged, [](FWorldBuilderStatement& Event) { Event.Stage = EWorldBuilderStage::Finished; });
	Add(EventStrike, EKind::StrikeCalled, [](FWorldBuilderStatement& Event) { Event.CalledStrike = static_cast<uint8>(GivenStrike) + 1; });
	const FString Problems = ListEventProblems(*M_Editor);
	Check(Problems.IsEmpty(), TEXT("event_test_has_no_problems"), Problems);
}

void UWorldBuilderEditorTestSubsystem::AddCoopEvents()
{
	using namespace WorldBuilderEditorEventStepsPrivate;
	constexpr float SecondsOnMap = 3.f;
	const EWorldBuilderTool OldTool = M_Editor->GetSettings().Tool;
	M_Editor->GetSettings().Tool = EWorldBuilderTool::Points;
	M_Editor->ApplySettings();
	const int32 Point = PlacePoint(TEXT("Outpost"), CoopLossPlace);
	M_Editor->GetSettings().Tool = EWorldBuilderTool::Triggers;
	M_Editor->ApplySettings();
	FCommands& Commands = M_Editor->GetMission().GetTriggers();
	const int32 Variable = M_Editor->GetDocument()->Mission.Variables[0].Id;
	AddEventTrigger(Commands, EventTargets);
	AddEventLine(Commands, EKind::TimePassed, [](FWorldBuilderStatement& Event) { Event.Minutes = 0.f; });
	const int32 Squad = CreateForEvent(Commands, *M_Editor->GetCatalog(), ESide::SecondPlayer, EUnits::Infantry, Point);
	AddEventLine(Commands, EKind::Wait, [](FWorldBuilderStatement& Action) { Action.Seconds = SecondsOnMap; });
	DestroyMade(Commands, Squad);
	// The one of the first player must stay silent, or the co-op test counts too many triggers.
	for (const ESide Side : {ESide::SecondPlayer, ESide::FirstPlayer})
	{
		AddEventTrigger(Commands, Side == ESide::SecondPlayer ? TEXT("second player") : TEXT("first player"));
		AddEventLine(Commands, EKind::AnyLost, [Side](FWorldBuilderStatement& Event)
		{
			Event.Place.Side = Side;
			Event.Place.Type = EWorldBuilderSearchType::Infantry;
		});
		// The value stays as it is: the message of the start shows it.
		AddEventLine(Commands, EKind::ChangeVariable, [Variable](FWorldBuilderStatement& Line)
		{
			Line.VariableId = Variable;
			Line.Value = 0;
		});
	}
	const FString Problems = ListEventProblems(*M_Editor);
	Check(Problems.IsEmpty(), TEXT("coop_events_have_no_problems"), Problems);
	M_Editor->GetSettings().Tool = OldTool;
	M_Editor->ApplySettings();
}

#endif
