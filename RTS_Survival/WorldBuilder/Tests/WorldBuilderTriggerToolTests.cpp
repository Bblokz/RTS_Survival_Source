// Copyright (C) Bas Blokzijl - All rights reserved.

// The tools around triggers: the search, where something is used, copies for another map, the newer templates, the log of a
// match from the builder and the trigger that it starts with.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderObjectiveProgress.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderVariableText.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderHistory.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderMissionEditor.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderTriggerCheck.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderTriggerChoices.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderTriggerLog.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderTriggerRunner.h"
#include "WorldBuilderTriggerTestParts.h"

namespace WorldBuilderTriggerToolTestsPrivate
{
	using namespace WorldBuilderTriggerTestParts;
	using EKind = EWorldBuilderStatementKind;
	using EField = EWorldBuilderField;
	using ELog = EWorldBuilderTriggerLogKind;

	constexpr int32 Seed = 1945;
	constexpr float LookSeconds = 2.f;
	constexpr int32 PointsId = 1;
	const FName PlayerUnit(TEXT("test_unit"));
	const FName EnemyUnit(TEXT("test_enemy"));

	UWorldBuilderCatalog& MakeCatalog()
	{
		UWorldBuilderCatalog* const Catalog = NewObject<UWorldBuilderCatalog>(GetTransientPackage());
		for (const FName Id : {PlayerUnit, EnemyUnit})
		{
			FWorldBuilderUnitEntry& Unit = Catalog->Units.AddDefaulted_GetRef();
			Unit.Id = Id;
			Unit.bIsForPlayer = Id == PlayerUnit;
		}
		return *Catalog;
	}

	int32 AddForce(FWorldBuilderDocument& Map, const EWorldBuilderGroupType Type)
	{
		FWorldBuilderGroup& Force = Map.Mission.Groups.AddDefaulted_GetRef();
		Force.Key = Map.TakeKey();
		Force.Type = Type;
		Force.Units = {{EnemyUnit, 2}};
		return Force.Key;
	}

	/** @return A mission with a region, a wave, guards, an objective and a variable. */
	TSharedRef<FWorldBuilderDocument> MakeMap()
	{
		constexpr double FarCm = 9000.0;
		const TSharedRef<FWorldBuilderDocument> Map =
			FWorldBuilderDocument::MakeNew(TEXT("Unit test"), TEXT("Test"), WorldBuilderLimits::SmallMapComponents);
		Map->Header.Type = EWorldBuilderMapType::Mission;
		FWorldBuilderPoint& Region = Map->Mission.Points.AddDefaulted_GetRef();
		Region.Key = Map->TakeKey();
		Region.Name = TEXT("Old mill");
		Region.Position = FVector2D(FarCm, FarCm);
		Region.Shape = EWorldBuilderRegionShape::Circle;
		Region.HalfSize = FVector2D(1000.0, 1000.0);
		AddForce(*Map, EWorldBuilderGroupType::AttackWave);
		AddForce(*Map, EWorldBuilderGroupType::Guard);
		FWorldBuilderObjective& Objective = Map->Mission.Objectives.AddDefaulted_GetRef();
		Objective.Title = TEXT("Survive");
		Objective.Kind = EWorldBuilderObjectiveKind::Survive;
		Objective.Minutes = 2.f;
		Map->Mission.Variables = {{PointsId, TEXT("Points"), 3}};
		return Map;
	}

	/** A builder on a map, as the trigger screen has it. */
	struct FBuilder
	{
		explicit FBuilder(const TSharedRef<FWorldBuilderDocument>& InMap, const TSharedRef<FWorldBuilderTriggerClipboard>& Clipboard)
			: Map(InMap)
			, Catalog(MakeCatalog())
		{
			Editor.Begin(*Map, Catalog, [this](FWorldBuilderEdit&& Edit) { History.Add(MoveTemp(Edit)); });
			Editor.GetTriggers().UseClipboard(Clipboard, Map);
		}

		FWorldBuilderTriggerEditor& Commands() { return Editor.GetTriggers(); }
		FWorldBuilderMission& Mission() const { return Map->Mission; }

		TSharedRef<FWorldBuilderDocument> Map;
		const UWorldBuilderCatalog& Catalog;
		FWorldBuilderHistory History;
		FWorldBuilderMissionEditor Editor;
	};

	FString ListErrors(const FWorldBuilderDocument& Map, const UWorldBuilderCatalog& Catalog)
	{
		FString Errors;
		for (const FWorldBuilderTriggerIssue& Found : WorldBuilderTriggerCheck::Find(Map, Catalog))
		{
			Errors += Found.Issue.bIsError ? Found.Issue.Text.ToString() + TEXT(" ") : FString();
		}
		return Errors;
	}

	/** A match of which the test decides how many units are in every region. */
	class FToolWorld final : public IWorldBuilderTriggerWorld
	{
	public:
		int32 Units = 0;
		int32 Left = FWorldBuilderObjectiveProgress::Waiting;
		TArray<EKind> Done;
		TArray<FString> Reports;

		virtual int32 CountUnitsIn(int32, EWorldBuilderTriggerSide) const override { return Units; }
		virtual int32 CountArrivals(int32) const override { return 1; }
		virtual int32 CountLiving(int32) const override { return 1; }
		virtual int32 GetObjectiveLeft(int32) const override { return Left; }
		virtual int32 GetResource(EWorldBuilderTriggerResource, EWorldBuilderTriggerSide) const override { return 0; }
		virtual ERTSGameDifficulty GetDifficulty() const override { return ERTSGameDifficulty::Normal; }
		virtual bool GetIsBaseAttacked(uint8) const override { return false; }
		virtual void Report(const FString& Text) override { Reports.Add(Text); }
		virtual int32 Execute(int32, int32, const FWorldBuilderStatement& Statement) override
		{
			Left = Statement.Kind == EKind::StartObjective ? 1 : Left;
			Done.Add(Statement.Kind);
			return INDEX_NONE;
		}
	};

	/** @return Kind, trigger, condition and how often of each line. */
	FString Describe(const FWorldBuilderTriggerLog& Log)
	{
		FString Lines;
		for (const FWorldBuilderTriggerLogLine& Line : Log.GetLines())
		{
			Lines += FString::Printf(TEXT("%d:%d:%d:%d "), static_cast<int32>(Line.Kind), Line.Trigger, Line.Condition, Line.Times);
		}
		return Lines.TrimEnd();
	}

	/** @return Every minute: false conditions first, then one that needs units in a region. */
	FWorldBuilderTrigger MakeHeldTrigger()
	{
		FWorldBuilderTrigger Trigger = MakeTrigger(1, {MakeStatement(EKind::EveryMinutes)}, {MakeStatement(EKind::WinMatch)});
		Trigger.Events[0].Minutes = 0.f;
		Trigger.bRepeats = true;
		Trigger.PauseSeconds = 0.f;
		FWorldBuilderStatement Off = MakeStatement(EKind::TimeIsBefore);
		Off.Minutes = 0.f;
		Off.bIsEnabled = false;
		FWorldBuilderStatement True = MakeStatement(EKind::TimeIsAfter);
		True.Minutes = 0.f;
		Trigger.Conditions = {Off, True, MakeStatement(EKind::UnitsInRegion, 5)};
		return Trigger;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderTriggerSearchTest, "RTS.WorldBuilder.TriggerSearch",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderTriggerSearchTest::RunTest(const FString&)
{
	using namespace WorldBuilderTriggerToolTestsPrivate;
	const UWorldBuilderCatalog& Catalog = MakeCatalog();
	const TSharedRef<FWorldBuilderDocument> Map = MakeMap();
	FWorldBuilderMission& Mission = Map->Mission;
	const int32 Region = Mission.Points[0].Key;
	const int32 Wave = Mission.Groups[0].Key;
	const FString Mark = WorldBuilderVariableTexts::MakeMark(PointsId);
	const FString Long = TEXT("A message that is much longer than what the sentence of its line has room for, up to the lighthouse ");
	FWorldBuilderTrigger Objective = MakeTrigger(3, {}, {});
	Objective.bIsForObjective = true;
	Objective.Objective = 0;
	Mission.Triggers = {
		MakeTrigger(1, {MakeStatement(EKind::UnitsEnter, Region)}, {MakeStatement(EKind::SendForce, Wave)}),
		MakeTrigger(2, {MakeStatement(EKind::MatchStarts)}, {MakeMessage(*(Long + Mark))}),
		Objective
	};
	Mission.Triggers[1].Comment = TEXT("Remember this");
	/** The places of the triggers that a search finds. */
	const auto Find = [&](const TCHAR* const Words)
	{
		TArray<int32> Found;
		for (const FWorldBuilderTrigger& Trigger : Mission.Triggers)
		{
			if (WorldBuilderTriggerSearch::GetHasWords(*Map, Catalog, Trigger, Words))
			{
				Found.Add(Trigger.Id);
			}
		}
		return Found;
	};
	TestTrue(TEXT("No words: all"), Find(TEXT("")).Num() == 3);
	TestTrue(TEXT("A name, in small letters"), Find(TEXT("test 2")) == TArray<int32>{2});
	TestTrue(TEXT("A comment"), Find(TEXT("remember")) == TArray<int32>{2});
	TestTrue(TEXT("The name of a region"), Find(TEXT("old mill")) == TArray<int32>{1});
	const FString WaveName = WorldBuilderTriggerChoices::Get(*Map, Catalog, EField::Target, Wave).Name.ToString();
	TestTrue(TEXT("The name of a force"), not WaveName.IsEmpty() && Find(*WaveName) == TArray<int32>{1});
	TestTrue(TEXT("The name of a variable in a text"), Find(TEXT("points")) == TArray<int32>{2});
	TestTrue(TEXT("The end of a long text"), Find(TEXT("lighthouse")) == TArray<int32>{2});
	TestTrue(TEXT("The objective that it decides"), Find(TEXT("survive")) == TArray<int32>{3});
	TestTrue(TEXT("Nothing"), Find(TEXT("no such words")).IsEmpty());

	const auto Users = [&Mission](const EField Field, const int32 Key) { return WorldBuilderTriggerSearch::ListUsers(Mission, {Field, Key}); };
	TestTrue(TEXT("Users of a region"), Users(EField::Place, Region) == TArray<int32>{1});
	TestTrue(TEXT("Users of a force"), Users(EField::Target, Wave) == TArray<int32>{1});
	TestTrue(TEXT("Users of another force"), Users(EField::Target, Mission.Groups[1].Key).IsEmpty());
	TestTrue(TEXT("Users of an objective"), Users(EField::Objective, 0) == TArray<int32>{3});
	TestTrue(TEXT("Users of a variable"), Users(EField::Variable, PointsId) == TArray<int32>{2});
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderTriggerUseTest, "RTS.WorldBuilder.TriggerUses",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderTriggerUseTest::RunTest(const FString&)
{
	using namespace WorldBuilderTriggerToolTestsPrivate;
	FBuilder Builder(MakeMap(), MakeShared<FWorldBuilderTriggerClipboard>());
	FWorldBuilderTriggerEditor& Commands = Builder.Commands();
	TestFalse(TEXT("All triggers at first"), Commands.GetUse().IsSet());
	Commands.ShowUses({EField::Place, Builder.Mission().Points[0].Key});
	TestTrue(TEXT("Those of a region"), Commands.GetUse().IsSet());
	Builder.Mission().Points.Reset();
	TestFalse(TEXT("The region is gone"), Commands.GetUse().IsSet());
	Commands.ShowUses({EField::Objective, 0});
	TestTrue(TEXT("Those of an objective"), Commands.GetUse().IsSet());
	Builder.Mission().Objectives.Insert(FWorldBuilderObjective(), 0);
	TestFalse(TEXT("Its place means another one now"), Commands.GetUse().IsSet());
	Commands.ShowUses({EField::Variable, PointsId});
	TestTrue(TEXT("Those of a variable"), Commands.GetUse().IsSet());
	Commands.ForgetUse();
	TestFalse(TEXT("All triggers again"), Commands.GetUse().IsSet());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderTriggerOtherMapTest, "RTS.WorldBuilder.TriggerOtherMap",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderTriggerOtherMapTest::RunTest(const FString&)
{
	using namespace WorldBuilderTriggerToolTestsPrivate;
	const TSharedRef<FWorldBuilderTriggerClipboard> Clipboard = MakeShared<FWorldBuilderTriggerClipboard>();
	FBuilder From(MakeMap(), Clipboard);
	const int32 Region = From.Mission().Points[0].Key;
	FWorldBuilderStatement Attack = MakeStatement(EKind::OrderAttack, Region);
	Attack.TargetKey = WorldBuilderFields::JustCreated;
	FWorldBuilderTrigger Trigger = MakeTrigger(1, {MakeStatement(EKind::UnitsEnter, Region)}, {
		MakeStatement(EKind::StartObjective, 0), Attack, MakeStatement(EKind::ChangeVariable, PointsId),
		MakeMessage(*WorldBuilderVariableTexts::MakeMark(PointsId)), MakeStatement(EKind::TurnTriggerOff, 1),
		MakeStatement(EKind::RunTrigger, 2)
	});
	From.Mission().Triggers = {Trigger, MakeTrigger(2, {}, {})};
	From.Commands().SelectTrigger(1);
	TestTrue(TEXT("Copy"), From.Commands().Copy() && not Clipboard->GetIsFromOtherMap());

	// The same numbers mean other things here.
	FBuilder To(MakeMap(), Clipboard);
	To.Mission().Variables = {{PointsId, TEXT("Something else"), 0}};
	To.Mission().Triggers = {MakeTrigger(1, {}, {}), MakeTrigger(2, {}, {})};
	const FWorldBuilderMission Before = To.Mission();
	TestTrue(TEXT("Paste on another map"), Clipboard->GetIsFromOtherMap() && To.Commands().GetCanPaste() && To.Commands().Paste());
	const FWorldBuilderTrigger& Pasted = *To.Commands().GetTrigger();
	const TArray<FWorldBuilderStatement>& Actions = Pasted.Actions;
	TestEqual(TEXT("It keeps its name"), Pasted.Name, Trigger.Name);
	TestTrue(TEXT("Region and objective are empty"), Pasted.Events[0].PointKey == INDEX_NONE && Actions[0].Objective == INDEX_NONE);
	TestTrue(TEXT("The units just created stay"), Actions[1].PointKey == INDEX_NONE && Actions[1].TargetKey == WorldBuilderFields::JustCreated);
	TestTrue(TEXT("Itself is the copy, another trigger is empty"), Actions[4].TriggerId == Pasted.Id && Actions[5].TriggerId == INDEX_NONE);
	const TArray<FWorldBuilderVariable>& Variables = To.Mission().Variables;
	if (TestEqual(TEXT("The variable comes along"), Variables.Num(), 2))
	{
		TestTrue(TEXT("With its name and start"), Variables[1].Name == TEXT("Points") && Variables[1].Start == 3 && Variables[1].Id != PointsId);
		TestTrue(TEXT("Line and text name it"), Actions[2].VariableId == Variables[1].Id
		         && WorldBuilderVariableTexts::ListIds(Actions[3].Text) == TArray<int32>{Variables[1].Id});
	}
	TestTrue(TEXT("Pasted again it finds the variable"), To.Commands().Paste() && Variables.Num() == 2);
	To.History.Undo(*To.Map, To.Map->Terrain);
	To.History.Undo(*To.Map, To.Map->Terrain);
	TestTrue(TEXT("Each paste is one step of undo"), To.Mission() == Before && not To.History.GetCanUndo());

	To.Commands().Paste();
	To.Commands().SelectStatement({EWorldBuilderStatementRole::Action, 2});
	TestTrue(TEXT("A copy of this map is an ordinary one again"), To.Commands().Copy() && not Clipboard->GetIsFromOtherMap());
	Clipboard->EnterMap(To.Map);
	TestFalse(TEXT("The same map is no other one"), Clipboard->GetIsFromOtherMap());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderTriggerOtherMapKeysTest, "RTS.WorldBuilder.TriggerOtherMapKeys",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderTriggerOtherMapKeysTest::RunTest(const FString&)
{
	using namespace WorldBuilderTriggerToolTestsPrivate;
	constexpr int32 Old = 77;
	const TSharedRef<FWorldBuilderDocument> First = MakeMap();
	const TSharedRef<FWorldBuilderDocument> Second = MakeMap();
	First->Mission.Variables = {{Old, TEXT("Old"), 0}};
	for (const FWorldBuilderStatementInfo& Info : WorldBuilderStatements::GetAll())
	{
		FWorldBuilderTriggerClipboard Clipboard;
		Clipboard.EnterMap(First);
		Clipboard.Take({MakeStatement(Info.Kind, Old)}, First->Mission);
		Clipboard.EnterMap(Second);
		TArray<FWorldBuilderStatement> Lines = Clipboard.GetLines();
		// No room for a new one.
		TArray<FWorldBuilderVariable> Full;
		while (Full.Num() < WorldBuilderVariableLimits::MaxVariables)
		{
			const int32 Id = WorldBuilderVariables::GetFreeId(Full);
			Full.Add({Id, FString::Printf(TEXT("Full %d"), Id), 0});
		}
		const bool bAddsNone = Clipboard.FitVariables(Full, Lines).IsEmpty();
		bool bIsEmpty = true;
		WorldBuilderStatements::ForEachKey(Lines[0], [&bIsEmpty](EField, const int32& Key) { bIsEmpty &= Key == INDEX_NONE; });
		TestTrue(Info.Name.ToString() + TEXT(" names nothing of the old map"), bIsEmpty && bAddsNone);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderTriggerCopyReusedIdTest, "RTS.WorldBuilder.TriggerCopyReusedId",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderTriggerCopyReusedIdTest::RunTest(const FString&)
{
	using namespace WorldBuilderTriggerToolTestsPrivate;
	FBuilder Builder(MakeMap(), MakeShared<FWorldBuilderTriggerClipboard>());
	FWorldBuilderTriggerEditor& Commands = Builder.Commands();
	FWorldBuilderMission& Mission = Builder.Mission();
	Mission.Triggers = {
		MakeTrigger(1, {}, {MakeStatement(EKind::RunTrigger, 2), MakeStatement(EKind::TurnTriggerOff, 1)}), MakeTrigger(2, {}, {})
	};
	Mission.Triggers[1].Name = TEXT("Old");
	const TSharedRef<FWorldBuilderTriggerLog> Log = MakeShared<FWorldBuilderTriggerLog>(Builder.Map, INDEX_NONE);
	Log->Add(ELog::Ran, 1, 1.f);
	Log->Add(ELog::Ran, 0, 1.f);
	Commands.WatchLog(Log);
	const FWorldBuilderTriggerLogLine Old = Log->GetLines()[0];
	const FWorldBuilderTriggerLogLine Kept = Log->GetLines()[1];
	TestTrue(TEXT("The log knows the trigger"), Log->FindPresent(Mission, Old) == &Mission.Triggers[1]);

	Commands.SelectTrigger(1);
	Commands.Copy();
	Commands.SelectTrigger(2);
	Commands.DeleteSelected();
	TestNull(TEXT("It is gone"), Log->FindPresent(Mission, Old));
	Builder.History.Undo(*Builder.Map, Builder.Map->Terrain);
	Builder.Editor.CheckSelection();
	TestNotNull(TEXT("Undo brings the same one back"), Log->FindPresent(Mission, Old));
	Commands.SelectTrigger(2);
	Commands.DeleteSelected();
	Commands.AddTrigger();
	TestEqual(TEXT("A new trigger gets the number of the deleted one"), Commands.GetSelectedTrigger(), 2);
	TestNull(TEXT("The log does not mistake it for the old one"), Log->FindPresent(Mission, Old));
	TestNotNull(TEXT("The others are still known"), Log->FindPresent(Mission, Kept));
	TestTrue(TEXT("Paste"), Commands.Paste());
	const TArray<FWorldBuilderStatement>& Actions = Commands.GetTrigger()->Actions;
	TestEqual(TEXT("The copy does not run the new one"), Actions[0].TriggerId, static_cast<int32>(INDEX_NONE));
	TestEqual(TEXT("It still names itself"), Actions[1].TriggerId, Commands.GetSelectedTrigger());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderTriggerCopyFlightTest, "RTS.WorldBuilder.TriggerCopyFlight",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderTriggerCopyFlightTest::RunTest(const FString&)
{
	using namespace WorldBuilderTriggerToolTestsPrivate;
	const TSharedRef<FWorldBuilderDocument> First = MakeMap();
	FWorldBuilderTriggerClipboard Clipboard;
	Clipboard.EnterMap(First);
	Clipboard.Take({MakeStatement(EKind::FlyCamera), MakeMessage(TEXT("Test"))}, First->Mission);
	Clipboard.Follow(First->Mission);
	TestTrue(TEXT("On its own map the flight stays on"), Clipboard.GetLines()[0].bIsEnabled);
	Clipboard.EnterMap(MakeMap());
	TestFalse(TEXT("On another map its number means other shots, so the line is off"), Clipboard.GetLines()[0].bIsEnabled);
	TestTrue(TEXT("Other lines stay on"), Clipboard.GetLines()[1].bIsEnabled);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderTemplateSideTest, "RTS.WorldBuilder.TriggerTemplateSides",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderTemplateSideTest::RunTest(const FString&)
{
	using namespace WorldBuilderTriggerToolTestsPrivate;
	/** @return The triggers of a template on a map of which the forces are in this order. */
	const auto Make = [](const EWorldBuilderTriggerTemplate Template, const TArray<EWorldBuilderGroupType>& Forces)
	{
		const TSharedRef<FWorldBuilderDocument> Map = MakeMap();
		Map->Mission.Groups.Reset();
		for (const EWorldBuilderGroupType Type : Forces)
		{
			AddForce(*Map, Type);
		}
		FBuilder Builder(Map, MakeShared<FWorldBuilderTriggerClipboard>());
		Builder.Commands().AddTemplate(Template);
		return Map;
	};
	using ETemplate = EWorldBuilderTriggerTemplate;
	using EGroup = EWorldBuilderGroupType;
	for (const ETemplate Template : {ETemplate::Ambush, ETemplate::Alarm, ETemplate::RepeatingWaves, ETemplate::BossWave})
	{
		const FString Number = FString::Printf(TEXT("Template %d "), static_cast<int32>(Template));
		const TSharedRef<FWorldBuilderDocument> Both = Make(Template, {EGroup::Own, EGroup::AttackWave});
		TestEqual(Number + TEXT("sends the enemy"), FindAction(Both->Mission.Triggers[0], EKind::SendForce).TargetKey, Both->Mission.Groups[1].Key);
		const TSharedRef<FWorldBuilderDocument> Alone = Make(Template, {EGroup::Own});
		TestEqual(Number + TEXT("does not send the player"), FindAction(Alone->Mission.Triggers[0], EKind::SendForce).TargetKey,
		          static_cast<int32>(INDEX_NONE));
	}
	const TSharedRef<FWorldBuilderDocument> Boss = Make(ETemplate::BossWave, {EGroup::Own, EGroup::AttackWave});
	TestTrue(TEXT("The mark and the reward are for the same wave"), Boss->Mission.Triggers[1].Events[0].TargetKey == Boss->Mission.Groups[1].Key
	         && Boss->Mission.Triggers[2].Events[0].TargetKey == Boss->Mission.Groups[1].Key);
	const TSharedRef<FWorldBuilderDocument> Wave = Make(ETemplate::Alarm, {EGroup::Own, EGroup::AttackWave});
	TestEqual(TEXT("The loss of an enemy gives the alarm"), Wave->Mission.Triggers[0].Events[0].TargetKey, Wave->Mission.Groups[1].Key);
	const TSharedRef<FWorldBuilderDocument> Post = Make(ETemplate::Alarm, {EGroup::Own, EGroup::AttackWave, EGroup::Guard});
	TestEqual(TEXT("Rather one that is there already"), Post->Mission.Triggers[0].Events[0].TargetKey, Post->Mission.Groups[2].Key);
	const TSharedRef<FWorldBuilderDocument> NoConvoy = Make(ETemplate::Escort, {EGroup::Guard, EGroup::AttackWave});
	const FWorldBuilderTrigger& Escort = NoConvoy->Mission.Triggers[0];
	TestTrue(TEXT("Nobody escorts the enemy"), Escort.Complete.Conditions[1].TargetKey == INDEX_NONE
	         && Escort.Fail.Conditions[0].TargetKey == INDEX_NONE);
	TestFalse(TEXT("The check asks for a force"), ListErrors(*NoConvoy, MakeCatalog()).IsEmpty());
	const TSharedRef<FWorldBuilderDocument> Help = Make(ETemplate::Reinforcements, {EGroup::AttackWave});
	const FWorldBuilderStatement Create = FindAction(Help->Mission.Triggers[0], EKind::CreateUnits);
	TestTrue(TEXT("Reinforcements are for the players"), Create.Side == EWorldBuilderTriggerSide::Players && Create.UnitId == PlayerUnit);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderNewTemplateTest, "RTS.WorldBuilder.TriggerNewTemplates",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderNewTemplateTest::RunTest(const FString&)
{
	using namespace WorldBuilderTriggerToolTestsPrivate;
	const auto Make = [this](const EWorldBuilderTriggerTemplate Template)
	{
		const TSharedRef<FWorldBuilderDocument> Map = MakeMap();
		AddForce(*Map, EWorldBuilderGroupType::Own);
		FBuilder Builder(Map, MakeShared<FWorldBuilderTriggerClipboard>());
		Builder.Commands().AddTemplate(Template);
		const FString Errors = ListErrors(*Map, Builder.Catalog);
		TestTrue(FString::Printf(TEXT("Template %d has no errors: %s"), static_cast<int32>(Template), *Errors), Errors.IsEmpty());
		TestEqual(TEXT("It is one step of undo"), Builder.History.GetUndoCount(), 1);
		return Map;
	};
	const TSharedRef<FWorldBuilderDocument> Hold = Make(EWorldBuilderTriggerTemplate::HoldOut);
	const FWorldBuilderTrigger& HoldOut = Hold->Mission.Triggers[0];
	const float Minutes = HoldOut.Complete.Conditions[0].Minutes;
	TestTrue(TEXT("The countdown ends when the objective does"), HoldOut.bIsForObjective && HoldOut.Objective != INDEX_NONE
	         && FMath::IsNearlyEqual(FindAction(HoldOut, EKind::ShowCountdown).Seconds, Minutes * 60.f));
	const TSharedRef<FWorldBuilderDocument> Way = Make(EWorldBuilderTriggerTemplate::Escort);
	const FWorldBuilderTrigger& Escort = Way->Mission.Triggers[0];
	const int32 Convoy = Way->Mission.Groups.Last().Key;
	TestTrue(TEXT("It is about the force of the player"), Escort.Complete.Conditions[1].TargetKey == Convoy
	         && Escort.Fail.Conditions[0].TargetKey == Convoy);
	const TSharedRef<FWorldBuilderDocument> Wood = Make(EWorldBuilderTriggerTemplate::HiddenEnemies);
	const FWorldBuilderTrigger& Hidden = Wood->Mission.Triggers[0];
	TestTrue(TEXT("Enemy units appear and attack"), FindAction(Hidden, EKind::CreateUnits).UnitId == EnemyUnit
	         && FindAction(Hidden, EKind::OrderAttack).TargetKey == WorldBuilderFields::JustCreated);
	const TSharedRef<FWorldBuilderDocument> Field = Make(EWorldBuilderTriggerTemplate::BossWave);
	const TArray<FWorldBuilderTrigger>& Boss = Field->Mission.Triggers;
	const int32 Wave = Field->Mission.Groups[0].Key;
	TestTrue(TEXT("Three triggers about the same wave"), Boss.Num() == 3 && FindAction(Boss[0], EKind::SendForce).TargetKey == Wave
	         && Boss[1].Events[0].TargetKey == Wave && Boss[2].Events[0].TargetKey == Wave);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderTriggerLogTest, "RTS.WorldBuilder.TriggerLog",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderTriggerLogTest::RunTest(const FString&)
{
	using namespace WorldBuilderTriggerToolTestsPrivate;
	const TSharedRef<FWorldBuilderDocument> Map = MakeMap();
	Map->Mission.Triggers = {MakeHeldTrigger(), MakeTrigger(2, {}, {})};
	FWorldBuilderTriggerLog Log(Map, INDEX_NONE);
	TestTrue(TEXT("News"), Log.Add(ELog::Held, 0, 1.f, 2) && Log.Add(ELog::Held, 1, 2.f, 0));
	TestFalse(TEXT("The same again"), Log.Add(ELog::Held, 0, 3.f, 2));
	TestTrue(TEXT("Another condition is news"), Log.Add(ELog::Held, 0, 4.f, 1));
	TestTrue(TEXT("It runs"), Log.Add(ELog::Ran, 0, 5.f) && not Log.Add(ELog::Ran, 0, 6.f) && Log.Add(ELog::Ran, 1, 7.f));
	TestFalse(TEXT("Runs by turns only count up"), Log.Add(ELog::Ran, 0, 8.f));
	TestEqual(TEXT("Lines"), Describe(Log), TEXT("1:0:2:2 1:1:0:1 1:0:1:1 0:0:-1:3 0:1:-1:1"));
	TestTrue(TEXT("With the time of the last one"), Log.GetLines()[3].Seconds == 5.f && Log.GetLines()[3].LastSeconds == 8.f);
	TestTrue(TEXT("First and last time"), Log.GetLines()[0].Seconds == 1.f && Log.GetLines()[0].LastSeconds == 3.f);
	const FWorldBuilderStatement* const Condition = Log.FindCondition(Log.GetLines()[0]);
	TestTrue(TEXT("It knows the condition"), Condition && Condition->Kind == EKind::UnitsInRegion && not Log.FindCondition(Log.GetLines()[3]));
	Map->Mission.Triggers.Reset();
	TestTrue(TEXT("Also after the map has changed"), Log.FindTrigger(Log.GetLines()[1]) && Log.FindTrigger(Log.GetLines()[1])->Id == 2);
	TestTrue(TEXT("It belongs to this map"), Log.GetIsOf(*Map) && not Log.GetIsOf(*MakeMap()));
	const int32 Lines = Log.GetLines().Num();
	for (int32 Index = 0; Index < FWorldBuilderTriggerLog::MaxLines; ++Index)
	{
		Log.Add(ELog::Ran, Index % 2, 9.f);
	}
	TestEqual(TEXT("Two that run by turns do not fill it"), Log.GetLines().Num(), Lines);
	for (int32 Index = 0; Index < FWorldBuilderTriggerLog::RepeatLines; ++Index)
	{
		constexpr int32 FirstOther = 10;
		Log.Add(ELog::Ran, FirstOther + Index, 10.f);
	}
	TestTrue(TEXT("Long after the last time it is news again"), Log.Add(ELog::Ran, 0, 11.f));
	for (int32 Index = 0; Index < FWorldBuilderTriggerLog::MaxLines; ++Index)
	{
		constexpr int32 FirstOther = 100;
		Log.Add(ELog::Ran, FirstOther + Index, 12.f);
	}
	TestTrue(TEXT("It does not grow without end"), Log.GetLines().Num() == FWorldBuilderTriggerLog::MaxLines && Log.GetDropped() > 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderTestMatchTest, "RTS.WorldBuilder.TestMatch",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderTestMatchTest::RunTest(const FString&)
{
	using namespace WorldBuilderTriggerToolTestsPrivate;
	const TSharedRef<FWorldBuilderDocument> Map = MakeMap();
	Map->Mission.Triggers = {MakeTrigger(5, {}, {}), MakeTrigger(8, {}, {})};
	const FGuid Id = Map->Header.Id;
	constexpr bool bOnTheWay = true;
	FWorldBuilderTestMatch Match;
	TestFalse(TEXT("A normal match"), Match.Begin(Id).IsValid());
	Match.Plan(Map, 8);
	Match.HandleLevelOpened(bOnTheWay);
	TestFalse(TEXT("Another map"), Match.Begin(FGuid::NewGuid()).IsValid());
	const TSharedPtr<FWorldBuilderTriggerLog> Log = Match.Begin(Id);
	if (not TestTrue(TEXT("The match of the plan"), Log.IsValid() && Match.GetNewest() == Log && Log->GetFirstTrigger() == 1))
	{
		return false;
	}
	Match.HandleLevelOpened(not bOnTheWay);
	Log->Add(ELog::Ran, 0, 1.f);
	const TSharedPtr<FWorldBuilderTriggerLog> Again = Match.Begin(Id);
	TestTrue(TEXT("The match is restarted with an empty log"), Again.IsValid() && Again != Log && Again->GetLines().IsEmpty()
	         && Again->GetFirstTrigger() == 1);
	Match.HandleLevelOpened(not bOnTheWay);
	// The main menu.
	Match.HandleLevelOpened(not bOnTheWay);
	TestFalse(TEXT("A normal match of the same map afterwards"), Match.Begin(Id).IsValid());
	TestTrue(TEXT("The log waits for the builder, once"), Match.GetNewest() == Again && Match.TakeIsUnseen() && not Match.TakeIsUnseen());
	Match.Plan(Map, INDEX_NONE);
	Match.HandleLevelOpened(not bOnTheWay);
	TestFalse(TEXT("The lobby was closed and another level opened"), Match.Begin(Id).IsValid());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderTriggerWatchTest, "RTS.WorldBuilder.TriggerWatch",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderTriggerWatchTest::RunTest(const FString&)
{
	using namespace WorldBuilderTriggerToolTestsPrivate;
	const TSharedRef<FWorldBuilderDocument> Map = MakeMap();
	Map->Mission.Triggers = {MakeHeldTrigger()};
	const TSharedRef<FWorldBuilderTriggerLog> Log = MakeShared<FWorldBuilderTriggerLog>(Map, INDEX_NONE);
	FToolWorld Watched;
	FToolWorld Normal;
	FWorldBuilderTriggerRunner WatchedRunner(Map->Mission.Triggers, Watched, Seed);
	FWorldBuilderTriggerRunner NormalRunner(Map->Mission.Triggers, Normal, Seed);
	WatchedRunner.Watch(Log);
	for (const int32 Units : {0, 0, 0, 1})
	{
		Watched.Units = Units;
		Normal.Units = Units;
		WatchedRunner.Advance(LookSeconds);
		NormalRunner.Advance(LookSeconds);
	}
	TestEqual(TEXT("Held by the third condition, then it runs"), Describe(*Log), TEXT("1:0:2:3 0:0:-1:1"));
	TestTrue(TEXT("The match goes the same way without a log"), Watched.Done == Normal.Done && Watched.Done.Num() == 1);
	TestTrue(TEXT("Only the log says why"), Normal.Reports.Num() == 1 && Watched.Reports.Num() == 2 && Watched.Reports[1] == Normal.Reports[0]);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderFirstTriggerTest, "RTS.WorldBuilder.FirstTrigger",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderFirstTriggerTest::RunTest(const FString&)
{
	using namespace WorldBuilderTriggerToolTestsPrivate;
	const TSharedRef<FWorldBuilderDocument> Map = MakeMap();
	/** Runs the match twice as long as a look. @return The world afterwards. */
	const auto Play = [&Map](const TArray<FWorldBuilderTrigger>& Triggers, const int32 Chosen)
	{
		Map->Mission.Triggers = Triggers;
		FToolWorld World;
		FWorldBuilderTriggerRunner Runner(Triggers, World, Seed);
		Runner.Watch(MakeShared<FWorldBuilderTriggerLog>(Map, Chosen));
		Runner.Advance(LookSeconds);
		Runner.Advance(LookSeconds);
		return World.Done;
	};
	FWorldBuilderTrigger Late = MakeTrigger(1, {MakeStatement(EKind::TimePassed)}, {MakeStatement(EKind::WinMatch)});
	Late.Events[0].Minutes = 90.f;
	Late.Conditions = {MakeStatement(EKind::UnitsInRegion, 5)};
	Late.bIsInitiallyOn = false;
	TestTrue(TEXT("Nothing happens by itself"), Play({Late}, INDEX_NONE).IsEmpty());
	TestTrue(TEXT("The chosen one runs once, also when it is off and its condition is false"), Play({Late}, 0) == TArray<EKind>{EKind::WinMatch});
	FWorldBuilderTrigger Disabled = Late;
	Disabled.bIsEnabled = false;
	TestTrue(TEXT("Not when it is disabled"), Play({Disabled}, 0).IsEmpty());
	TestTrue(TEXT("A place that is not there"), Play({Late}, 3).IsEmpty());
	FWorldBuilderTrigger Starts = MakeTrigger(1, {MakeStatement(EKind::MatchStarts)}, {MakeStatement(EKind::WinMatch)});
	TestTrue(TEXT("One that would run at the start anyway runs once"), Play({Starts}, 0).Num() == 1);
	FWorldBuilderTrigger Objective = MakeTrigger(1, {}, {MakeStatement(EKind::WinMatch)});
	Objective.bIsForObjective = true;
	Objective.Objective = 0;
	Objective.Conditions = {MakeStatement(EKind::UnitsInRegion, 5)};
	TestTrue(TEXT("Its objective waits"), Play({Objective}, INDEX_NONE).IsEmpty());
	TestTrue(TEXT("Its objective starts at once"), Play({Objective}, 0) == TArray<EKind>{EKind::StartObjective, EKind::WinMatch});
	return true;
}

#endif
