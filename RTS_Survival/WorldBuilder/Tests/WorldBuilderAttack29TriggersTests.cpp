// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "RTS_Survival/Game/Difficulty/GameDifficulty.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderHistory.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderMissionEditor.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderTriggerCheck.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderTriggerSearch.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderTriggerRunner.h"
#include "WorldBuilderTriggerTestParts.h"

namespace WorldBuilderAttack29TriggersPrivate
{
	using namespace WorldBuilderTriggerTestParts;
	using EField = EWorldBuilderField;
	using EKind = EWorldBuilderStatementKind;
	using ERole = EWorldBuilderStatementRole;
	using EMap = EWorldBuilderMapType;
	using EObjective = EWorldBuilderObjectiveKind;
	using ESide = EWorldBuilderTriggerSide;

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr int32 FirstTrigger = 1;
	constexpr int32 SecondTrigger = 2;
	constexpr int32 FirstLine = 0;
	constexpr int32 FirstObjective = 0;
	constexpr int32 Seed = 29;
	constexpr float LookSeconds = 0.5f;
	constexpr FWorldBuilderStatementPlace FirstAction{ERole::Action, FirstLine};
	const FText EditLabel = FText::FromString(TEXT("Edit the selected field"));

	/** The mission editor's commands, using the same clipboard and history as the editor screen. */
	struct FBuilder
	{
		const TSharedRef<FWorldBuilderDocument> Document =
			FWorldBuilderDocument::MakeNew(TEXT("Attack 29"), TEXT("Tester"), WorldBuilderLimits::SmallMapComponents);
		UWorldBuilderCatalog& Catalog = *NewObject<UWorldBuilderCatalog>(GetTransientPackage());
		FWorldBuilderHistory History;
		FWorldBuilderMissionEditor Editor;

		explicit FBuilder(const EMap Type = EMap::Mission,
		                  const TSharedRef<FWorldBuilderTriggerClipboard>& Clipboard = MakeShared<FWorldBuilderTriggerClipboard>())
		{
			Document->Header.Type = Type;
			Editor.Begin(*Document, Catalog, [this](FWorldBuilderEdit&& Edit) { History.Add(MoveTemp(Edit)); });
			Commands().UseClipboard(Clipboard, Document);
		}

		FWorldBuilderTriggerEditor& Commands()
		{
			return Editor.GetTriggers();
		}

		bool ApplyHistory(const bool bUndo)
		{
			Editor.FinishEdit();
			const FWorldBuilderEdit* const Edit = bUndo ? History.Undo(*Document, Document->Terrain) : History.Redo(*Document, Document->Terrain);
			if (not Edit)
			{
				return false;
			}
			Editor.CheckSelection((bUndo ? Edit->MissionAfter : Edit->MissionBefore).GetPtrOrNull());
			return true;
		}

		bool HasIssue(const TCHAR* const Words, const FWorldBuilderStatementPlace& Place, const bool bErrorsOnly = false) const
		{
			return WorldBuilderTriggerCheck::Find(*Document, Catalog).ContainsByPredicate([Words, &Place, bErrorsOnly](
				const FWorldBuilderTriggerIssue& Issue)
			{
				return Issue.TriggerId == FirstTrigger && Issue.Place == Place && (not bErrorsOnly || Issue.Issue.bIsError)
					&& Issue.Short.ToString().Contains(Words, ESearchCase::CaseSensitive);
			});
		}
	};

	/** Records the actions that reach the match after conditions and calculated numbers are evaluated. */
	class FQuietWorld final : public IWorldBuilderTriggerWorld
	{
	public:
		virtual int32 CountUnitsIn(const int32, const ESide) const override
		{
			return 0;
		}

		virtual int32 CountArrivals(const int32) const override
		{
			return 0;
		}

		virtual int32 CountLiving(const int32) const override
		{
			return 0;
		}

		virtual int32 GetObjectiveLeft(const int32) const override
		{
			return 0;
		}

		virtual int32 GetResource(const EWorldBuilderTriggerResource, const ESide) const override
		{
			return 0;
		}

		virtual ERTSGameDifficulty GetDifficulty() const override
		{
			return ERTSGameDifficulty::Normal;
		}

		virtual bool GetIsBaseAttacked(const uint8) const override
		{
			return false;
		}

		virtual void Report(const FString&) override
		{
		}

		virtual int32 Execute(const int32, const int32, const FWorldBuilderStatement& Statement) override
		{
			Actions.Add(Statement);
			return INDEX_NONE;
		}

		TArray<FWorldBuilderStatement> Actions;
	};

	FWorldBuilderTrigger MakeAtStart(const int32 Id, const TArray<FWorldBuilderStatement>& Actions)
	{
		return MakeTrigger(Id, {MakeStatement(EKind::MatchStarts)}, Actions);
	}

	int32 AddRegion(FWorldBuilderDocument& Document)
	{
		constexpr double RadiusCm = 1500.0;
		FWorldBuilderPoint& Region = Document.Mission.Points.AddDefaulted_GetRef();
		Region.Key = Document.TakeKey();
		Region.Name = TEXT("Depot");
		Region.Shape = EWorldBuilderRegionShape::Circle;
		Region.HalfSize = FVector2D(RadiusCm);
		return Region.Key;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack29TriggersPastedLineCountsItsOwnRunsTest,
	"RTS.WorldBuilder.Attack29.TriggersPastedLineCountsItsOwnRuns", WorldBuilderAttack29TriggersPrivate::Flags)

bool FWorldBuilderAttack29TriggersPastedLineCountsItsOwnRunsTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack29TriggersPrivate;
	const TSharedRef<FWorldBuilderTriggerClipboard> Clipboard = MakeShared<FWorldBuilderTriggerClipboard>();
	FBuilder Source(EMap::Mission, Clipboard);
	Source.Document->Mission.Triggers = {MakeAtStart(FirstTrigger, {MakeStatement(EKind::GiveResource)})};
	FWorldBuilderTriggerEditor& SourceCommands = Source.Commands();
	SourceCommands.SelectTrigger(FirstTrigger);
	SourceCommands.SelectStatement(FirstAction);
	if (not TestTrue(TEXT("The source gift is calculated from this trigger's runs"), SourceCommands.AddStep(EField::Amount, EKind::NumberOfRuns))
	    || not TestTrue(TEXT("The player copies the gift line"), SourceCommands.Copy()))
	{
		return false;
	}

	FBuilder Destination(EMap::Mission, Clipboard);
	FWorldBuilderMission& Mission = Destination.Document->Mission;
	Mission.Triggers = {MakeTrigger(FirstTrigger, {}, {MakeMessage(TEXT("Only runs when called"))}), MakeAtStart(SecondTrigger, {})};
	FWorldBuilderTriggerEditor& DestinationCommands = Destination.Commands();
	DestinationCommands.SelectTrigger(SecondTrigger);
	if (not TestTrue(TEXT("The player pastes the gift into a trigger in another map"), DestinationCommands.Paste()))
	{
		return false;
	}
	const FWorldBuilderStatement* const Pasted = DestinationCommands.GetLine();
	const FWorldBuilderNumberStep* const Step = Pasted && not Pasted->Numbers.IsEmpty() ? &Pasted->Numbers[FirstLine] : nullptr;
	TestEqual(TEXT("This trigger in the pasted calculation means the receiving trigger"), Step ? Step->Source.TriggerId : INDEX_NONE,
	          SecondTrigger);
	FQuietWorld World;
	FWorldBuilderTriggerRunner Runner(Mission.Triggers, World, Seed, Mission.Variables);
	Runner.Advance(LookSeconds);
	constexpr int32 FirstRunGift = 1;
	TestTrue(TEXT("At match start the pasted gift gives one resource for the receiving trigger's first run"),
	         World.Actions.ContainsByPredicate([](const FWorldBuilderStatement& Action)
	{
		return Action.Kind == EKind::GiveResource && Action.Amount == FirstRunGift;
	}));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack29TriggersShowPatrolRouteTest,
	"RTS.WorldBuilder.Attack29.TriggersShowPatrolRoute", WorldBuilderAttack29TriggersPrivate::Flags)

bool FWorldBuilderAttack29TriggersShowPatrolRouteTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack29TriggersPrivate;
	FBuilder Builder;
	const FName PatrolUnit(TEXT("attack29_patrol_unit"));
	Builder.Catalog.Units.AddDefaulted_GetRef().Id = PatrolUnit;
	constexpr double StopDistanceCm = 2500.0;
	FWorldBuilderGroup Patrol;
	Patrol.Type = EWorldBuilderGroupType::Patrol;
	Patrol.Units.Add({PatrolUnit});
	Patrol.Route.Add({FVector2D(StopDistanceCm, 0.0)});
	Patrol.Route.Add({FVector2D(0.0, StopDistanceCm)});
	const int32 PatrolKey = Builder.Document->AddGroup(Patrol);
	Builder.Document->Mission.Triggers = {MakeAtStart(FirstTrigger, {})};
	FWorldBuilderTriggerEditor& Commands = Builder.Commands();
	Commands.SelectTrigger(FirstTrigger);
	if (not TestTrue(TEXT("A patrol with two stops has a route to show"), Patrol.GetHasGoal() && Patrol.GetHasWay())
	    || not TestTrue(TEXT("The player adds Show a route on the minimap"), Commands.AddStatement(EKind::ShowRoute)))
	{
		return false;
	}
	Commands.StartPick(EField::Route);
	Commands.Press(Patrol.Position, nullptr);
	const FWorldBuilderStatement* const Picked = Commands.GetLine();
	TestEqual(TEXT("Clicking the patrol lets the line show that patrol's route"), Picked ? Picked->TargetKey : INDEX_NONE, PatrolKey);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack29TriggersObjectiveKindDetachesDeciderTest,
	"RTS.WorldBuilder.Attack29.TriggersObjectiveKindDetachesDecider", WorldBuilderAttack29TriggersPrivate::Flags)

bool FWorldBuilderAttack29TriggersObjectiveKindDetachesDeciderTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack29TriggersPrivate;
	FBuilder Builder;
	Builder.Editor.AddObjective();
	Builder.Editor.SetObjectiveKind(EObjective::ByTrigger);
	FWorldBuilderTriggerEditor& Commands = Builder.Commands();
	if (not TestTrue(TEXT("The player gives the objective a trigger that decides it"), Commands.AddObjectiveTrigger(FirstObjective)))
	{
		return false;
	}
	const int32 DeciderId = Commands.GetSelectedTrigger();
	const auto GetBinding = [DeciderId](const FWorldBuilderMission& Mission)
	{
		const FWorldBuilderTrigger* const Decider = WorldBuilderTriggers::Find(Mission, DeciderId);
		return Decider ? Decider->Objective : INDEX_NONE;
	};
	const FWorldBuilderMission& Mission = Builder.Document->Mission;
	const FWorldBuilderTriggerUse Use{EField::Objective, FirstObjective};
	TestEqual(TEXT("The trigger starts bound to the objective"), GetBinding(Mission), FirstObjective);
	TestTrue(TEXT("Show uses initially lists the bound trigger"), WorldBuilderTriggerSearch::ListUsers(Mission, Use).Contains(DeciderId));
	Builder.Editor.SelectObjective(FirstObjective);
	Builder.Editor.SetObjectiveKind(EObjective::Survive);
	TestEqual(TEXT("After changing to Survive, the old trigger no longer owns the objective"), GetBinding(Mission), INDEX_NONE);
	TestFalse(TEXT("Show uses stops listing the old trigger after the objective changes kind"),
	          WorldBuilderTriggerSearch::ListUsers(Mission, Use).Contains(DeciderId));

	FText Error;
	const TSharedPtr<FWorldBuilderDocument> Reopened = FWorldBuilderDocument::FromBytes(Builder.Document->ToBytes(), Error);
	if (TestTrue(FString::Printf(TEXT("The edited map opens (%s)"), *Error.ToString()), Reopened.IsValid()))
	{
		TestNotNull(TEXT("The unbound trigger's work survives reopening"), WorldBuilderTriggers::Find(Reopened->Mission, DeciderId));
		TestEqual(TEXT("Saving and reopening leaves the binding as it appeared in the editor"), GetBinding(Reopened->Mission),
		          GetBinding(Mission));
	}
	constexpr bool bUndo = true;
	TestTrue(TEXT("Undo reverses the objective kind change"), Builder.ApplyHistory(bUndo));
	TestEqual(TEXT("Undo also restores the trigger's binding"), GetBinding(Mission), FirstObjective);
	TestTrue(TEXT("Redo reapplies the objective kind change"), Builder.ApplyHistory(not bUndo));
	TestEqual(TEXT("Redo also removes the old trigger's binding"), GetBinding(Mission), INDEX_NONE);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack29TriggersNegatedCraneCheckTest,
	"RTS.WorldBuilder.Attack29.TriggersNegatedCraneCheck", WorldBuilderAttack29TriggersPrivate::Flags)

bool FWorldBuilderAttack29TriggersNegatedCraneCheckTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack29TriggersPrivate;
	FBuilder Builder;
	const int32 Region = AddRegion(*Builder.Document);
	FWorldBuilderMission& Mission = Builder.Document->Mission;
	FWorldBuilderTrigger& Trigger = Mission.Triggers.Add_GetRef(MakeAtStart(FirstTrigger, {MakeMessage(TEXT("The depot is unclaimed"))}));
	Trigger.Conditions.Add(MakeStatement(EKind::CraneIsHeld, Region));
	constexpr FWorldBuilderStatementPlace Place{ERole::Condition, FirstLine};
	constexpr bool bErrorsOnly = true;
	TestTrue(TEXT("The positive test of ownership reports an error for an empty depot"),
	         Builder.HasIssue(TEXT("no supply crane"), Place, bErrorsOnly));
	Builder.Commands().SelectTrigger(FirstTrigger);
	Builder.Commands().SelectStatement(Place);
	Builder.Commands().EditStatement(EditLabel, [](FWorldBuilderStatement& Line) { Line.bIsNegated = true; });
	FQuietWorld EmptyDepot;
	FWorldBuilderTriggerRunner Runner(Mission.Triggers, EmptyDepot, Seed, Mission.Variables);
	Runner.Advance(LookSeconds);
	constexpr int32 OneMessage = 1;
	TestEqual(TEXT("No player holds a crane in the empty depot, so the message runs"), EmptyDepot.Actions.Num(), OneMessage);
	TestFalse(TEXT("The map check accepts the negated condition as usable when there is no crane"),
	          Builder.HasIssue(TEXT("no supply crane"), Place, bErrorsOnly));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack29TriggersGuestInPastedFormulaCheckTest,
	"RTS.WorldBuilder.Attack29.TriggersGuestInPastedFormulaCheck", WorldBuilderAttack29TriggersPrivate::Flags)

bool FWorldBuilderAttack29TriggersGuestInPastedFormulaCheckTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack29TriggersPrivate;
	const TSharedRef<FWorldBuilderTriggerClipboard> Clipboard = MakeShared<FWorldBuilderTriggerClipboard>();
	FBuilder Coop(EMap::Coop, Clipboard);
	Coop.Document->Mission.Triggers = {MakeAtStart(FirstTrigger, {MakeStatement(EKind::GiveResource)})};
	FWorldBuilderTriggerEditor& Source = Coop.Commands();
	Source.SelectTrigger(FirstTrigger);
	Source.SelectStatement(FirstAction);
	if (not TestTrue(TEXT("The gift can depend on the number of units of a side"), Source.AddStep(EField::Amount, EKind::NumberOfUnits)))
	{
		return false;
	}
	Source.EditStatement(EditLabel, [](FWorldBuilderStatement& Number) { Number.Side = ESide::SecondPlayer; });
	TestFalse(TEXT("The co-op check accepts a formula that counts the guest's units"), Coop.HasIssue(TEXT("second player"), FirstAction));
	Source.SelectTrigger(FirstTrigger);
	if (not TestTrue(TEXT("The player copies the co-op trigger"), Source.Copy()))
	{
		return false;
	}
	FBuilder Solo(EMap::Mission, Clipboard);
	if (not TestTrue(TEXT("The player pastes the co-op trigger into a solo mission"), Solo.Commands().Paste()))
	{
		return false;
	}
	Solo.Commands().SelectStatement(FirstAction);
	const FWorldBuilderStatement* const Gift = Solo.Commands().GetLine();
	TestTrue(TEXT("The pasted formula still asks for the guest's units in the solo mission"), Gift && not Gift->Numbers.IsEmpty()
	         && Gift->Numbers[FirstLine].Source.Side == ESide::SecondPlayer);
	TestTrue(TEXT("The solo map check warns on the gift whose calculation still counts a second player"),
	         Solo.HasIssue(TEXT("second player"), FirstAction));
	return true;
}

#endif
