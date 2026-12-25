// Copyright (C) Bas Blokzijl - All rights reserved.

// Steps of the automatic builder test for the orders that triggers give, made with the commands of the screen. The play test
// looks where the units are afterwards.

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

namespace WorldBuilderEditorOrderStepsPrivate
{
	using namespace WorldBuilderEditorTestPlaces;
	using EKind = EWorldBuilderStatementKind;
	using EField = EWorldBuilderField;
	using ERole = EWorldBuilderStatementRole;
	using ESide = EWorldBuilderTriggerSide;
	using EUnits = EWorldBuilderUnitKind;
	using FCommands = FWorldBuilderTriggerEditor;

	void AddOrderLine(FCommands& Commands, const EKind Kind, const TFunctionRef<void(FWorldBuilderStatement&)> Change)
	{
		Commands.AddStatement(Kind);
		Commands.EditStatement(FText::GetEmpty(), Change);
	}

	void AddOrderTrigger(FCommands& Commands, const TCHAR* const Name)
	{
		constexpr bool bIsFinal = true;
		Commands.AddTrigger();
		Commands.Rename(FString::Printf(TEXT("%s: %s"), OrderTestName, Name), bIsFinal);
	}

	int32 FindOrderPoint(const FWorldBuilderMission& Mission, const FVector2D& Place)
	{
		const FWorldBuilderPoint* const Found = Mission.Points.FindByPredicate([&Place](const FWorldBuilderPoint& Point)
		{
			return Point.Position == Place;
		});
		return Found ? Found->Key : INDEX_NONE;
	}

	FString ListOrderProblems(const UWorldBuilderEditor& Editor)
	{
		FString Problems;
		for (const FWorldBuilderTriggerIssue& Found : WorldBuilderTriggerCheck::Find(*Editor.GetDocument(), *Editor.GetCatalog()))
		{
			const FString Text = Found.Issue.Text.ToString();
			Problems += Text.Contains(OrderTestName) ? Text + TEXT(" ") : FString();
		}
		return Problems;
	}

	/** Adds the lines of the test as a player does, to the trigger that was made last. */
	class FOrderWriter
	{
	public:
		FOrderWriter(FCommands& Commands, const FWorldBuilderMission& Mission, const UWorldBuilderCatalog& Catalog)
			: M_Commands(Commands), M_Mission(Mission), M_Catalog(Catalog)
		{
		}

		/** @return What the lines below name the unit by. */
		int32 Create(const ESide Side, const EUnits Kind, const FVector2D& Place) const
		{
			const FWorldBuilderUnitEntry* const Unit = M_Catalog.Units.FindByPredicate([Side, Kind](const FWorldBuilderUnitEntry& Each)
			{
				return Each.bIsForPlayer == (Side == ESide::Players) && WorldBuilderUnitRules::GetKind(Each.Unit.ToTrainingOption()) == Kind;
			});
			AddOrderLine(M_Commands, EKind::CreateUnits, [&](FWorldBuilderStatement& Action)
			{
				Action.PointKey = FindOrderPoint(M_Mission, Place);
				Action.Side = Side;
				Action.UnitId = Unit ? Unit->Id : NAME_None;
				Action.Number = 1;
			});
			const FWorldBuilderTrigger& Trigger = *M_Commands.GetTrigger();
			return WorldBuilderFields::GetKeyOfMade(WorldBuilderOwnIds::Get(Trigger, Trigger.Actions.Last()));
		}

		void Order(const EKind Kind, const int32 Units, const FVector2D& Place, const EWorldBuilderOrderTiming Timing) const
		{
			AddOrderLine(M_Commands, Kind, [&](FWorldBuilderStatement& Action)
			{
				Action.SetKey(EField::Attackers, Units);
				Action.PointKey = FindOrderPoint(M_Mission, Place);
				Action.OrderTiming = Timing;
			});
		}

	private:
		FCommands& M_Commands;
		const FWorldBuilderMission& M_Mission;
		const UWorldBuilderCatalog& M_Catalog;
	};
}

void UWorldBuilderEditorTestSubsystem::AddOrderSteps()
{
	using namespace WorldBuilderEditorOrderStepsPrivate;
	constexpr bool bPicture = true;
	const auto Select = [this](const TCHAR* const Name, const int32 Line)
	{
		M_Widget->GetTriggerScreen()->ClosePopup();
		FCommands& Commands = M_Editor->GetMission().GetTriggers();
		for (const FWorldBuilderTrigger& Trigger : M_Editor->GetDocument()->Mission.Triggers)
		{
			if (Trigger.Name == FString::Printf(TEXT("%s: %s"), OrderTestName, Name))
			{
				Commands.SelectTrigger(Trigger.Id);
				Commands.SelectStatement({ERole::Action, Line});
			}
		}
	};
	M_Steps.Add({TEXT("order_places"), [this] { StepOrderPlaces(); }, false});
	M_Steps.Add({TEXT("order_test"), [this] { StepOrderTriggers(); }, false});
	constexpr int32 AttackLine = 3;
	M_Steps.Add({TEXT("12i_attack_a_target"), [Select] { Select(OrderRow, AttackLine); }, bPicture});
	M_Steps.Add({TEXT("12i_enter_a_building"), [Select] { Select(OrderEnter, 1); }, bPicture});
	M_Steps.Add({TEXT("12i_order_actions"), [this]
	{
		M_Widget->GetTriggerScreen()->OpenStatementPicker(ERole::Action);
		M_Widget->GetTriggerScreen()->SearchPicker(TEXT("order"));
	}, bPicture});
	M_Steps.Add({TEXT("order_end"), [this]
	{
		M_Widget->GetTriggerScreen()->ClosePopup();
		M_Widget->CloseTriggerScreen();
		M_Editor->GetSettings().Tool = EWorldBuilderTool::Objectives;
		M_Editor->ApplySettings();
	}, false});
}

void UWorldBuilderEditorTestSubsystem::StepOrderPlaces()
{
	using namespace WorldBuilderEditorOrderStepsPrivate;
	const FWorldBuilderDocument& Document = *M_Editor->GetDocument();
	const int32 Before = Document.Objects.Num();
	Place(TEXT("garrison_bunker_1"), BunkerPlace);
	Check(Document.Objects.Num() == Before + 1, TEXT("place_a_bunker_to_enter"));
	M_Editor->GetSettings().Tool = EWorldBuilderTool::Points;
	M_Editor->ApplySettings();
	(void)PlacePoint(TEXT("Row start"), RowStart);
	(void)PlacePoint(TEXT("Corner"), RowCorner);
	(void)PlacePoint(TEXT("Row target"), RowFoe);
	(void)PlacePoint(TEXT("Row end"), RowEnd);
	(void)PlacePoint(TEXT("Patrol start"), PatrolStart);
	(void)PlacePoint(TEXT("Squad"), SquadStart);
	M_Editor->GetMission().SetPlacedShape(EWorldBuilderRegionShape::Circle);
	(void)PlacePoint(TEXT("Patrol end"), PatrolEnd);
	(void)PlacePoint(TEXT("Bunker"), BunkerPlace);
	M_Editor->GetMission().SetPlacedShape(EWorldBuilderRegionShape::None);
	// The trigger screen opens after the step that chooses its tool.
	M_Editor->GetSettings().Tool = EWorldBuilderTool::Triggers;
	M_Editor->ApplySettings();
	M_Editor->GetMission().GetTriggers().ReturnToScreen();
}

void UWorldBuilderEditorTestSubsystem::StepOrderTriggers()
{
	using namespace WorldBuilderEditorOrderStepsPrivate;
	using ETiming = EWorldBuilderOrderTiming;
	const FWorldBuilderMission& Mission = M_Editor->GetDocument()->Mission;
	FCommands& Commands = M_Editor->GetMission().GetTriggers();
	const FOrderWriter Writer(Commands, Mission, *M_Editor->GetCatalog());
	constexpr bool bIsFinal = true;
	constexpr float PatrolSeconds = 55.f;
	const auto AtStart = [](FWorldBuilderStatement& Event) { Event.Minutes = 0.f; };
	Commands.AddVariable(EWorldBuilderVariableType::Number);
	Commands.Rename(OrderVariable, bIsFinal);
	const int32 Variable = Commands.GetVariable() ? Commands.GetVariable()->Id : INDEX_NONE;
	const auto AddPoints = [&Commands, Variable](const EKind Event, const int32 Region, const int32 Points)
	{
		AddOrderLine(Commands, Event, [Region](FWorldBuilderStatement& Line)
		{
			Line.PointKey = Region;
			Line.Side = ESide::Players;
		});
		AddOrderLine(Commands, EKind::ChangeVariable, [Variable, Points](FWorldBuilderStatement& Line)
		{
			Line.VariableId = Variable;
			Line.Value = Points;
		});
	};

	AddOrderTrigger(Commands, OrderRow);
	AddOrderLine(Commands, EKind::TimePassed, AtStart);
	const int32 Foe = Writer.Create(ESide::Enemy, EUnits::LightTanks, RowFoe);
	// Else the enemy takes it along to defend its base, and the tank chases it over the whole map.
	Writer.Order(EKind::OrderPatrol, Foe, RowCorner, ETiming::Instead);
	const int32 Tank = Writer.Create(ESide::Players, EUnits::MediumTanks, RowStart);
	Writer.Order(EKind::OrderMove, Tank, RowCorner, ETiming::Instead);
	AddOrderLine(Commands, EKind::OrderAttackTarget, [Tank, Foe](FWorldBuilderStatement& Action)
	{
		Action.SetKey(EField::Attackers, Tank);
		Action.SetKey(EField::Foe, Foe);
		Action.OrderTiming = ETiming::After;
	});
	Writer.Order(EKind::OrderMove, Tank, RowEnd, ETiming::After);

	AddOrderTrigger(Commands, OrderPatrol);
	AddOrderLine(Commands, EKind::TimePassed, AtStart);
	const int32 Car = Writer.Create(ESide::Players, EUnits::ArmoredCars, PatrolStart);
	Writer.Order(EKind::OrderPatrol, Car, PatrolEnd, ETiming::Instead);
	AddOrderLine(Commands, EKind::Wait, [](FWorldBuilderStatement& Action) { Action.Seconds = PatrolSeconds; });
	AddOrderLine(Commands, EKind::OrderStop, [Car](FWorldBuilderStatement& Action) { Action.SetKey(EField::Attackers, Car); });

	AddOrderTrigger(Commands, OrderEnter);
	AddOrderLine(Commands, EKind::TimePassed, AtStart);
	const int32 Squad = Writer.Create(ESide::Players, EUnits::Infantry, SquadStart);
	Writer.Order(EKind::OrderEnter, Squad, BunkerPlace, ETiming::Instead);

	AddOrderTrigger(Commands, TEXT("back again"));
	Commands.EditTrigger(FText::GetEmpty(), [](FWorldBuilderTrigger& Trigger)
	{
		Trigger.MaxRuns = WorldBuilderTriggerLimits::NoMaxRuns;
		Trigger.PauseSeconds = WorldBuilderTriggerLimits::MinPauseSeconds;
	});
	AddPoints(EKind::UnitsEnter, FindOrderPoint(Mission, PatrolEnd), 1);
	AddOrderTrigger(Commands, TEXT("inside"));
	AddPoints(EKind::SquadEntersBuilding, FindOrderPoint(Mission, BunkerPlace), PointsForBunker);
	const FString Problems = ListOrderProblems(*M_Editor);
	Check(Problems.IsEmpty(), TEXT("order_test_has_no_problems"), Problems);
}

#endif
