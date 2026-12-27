// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "RTS_Survival/Game/Difficulty/GameDifficulty.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderMissionEditor.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderTriggerCheck.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderTriggerChoices.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderTriggerRunner.h"
#include "WorldBuilderBranchTestParts.h"

namespace WorldBuilderAttack27TriggersPrivate
{
	using WorldBuilderBranchTestParts::MakeBlock;
	using namespace WorldBuilderTriggerTestParts;
	using EField = EWorldBuilderField;
	using EGroup = EWorldBuilderGroupType;
	using EKind = EWorldBuilderStatementKind;
	using ERole = EWorldBuilderStatementRole;
	using ETemplate = EWorldBuilderTriggerTemplate;
	using FStatements = TArray<FWorldBuilderStatement>;

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr int32 TriggerId = 1;
	constexpr int32 FirstLine = 0;
	constexpr int32 OneWave = 1;
	const FName PlayerSquad(TEXT("test_player_squad"));
	const FName EnemySquad(TEXT("test_enemy_squad"));

	const UWorldBuilderCatalog& MakeCatalog()
	{
		UWorldBuilderCatalog* const Catalog = NewObject<UWorldBuilderCatalog>(GetTransientPackage());
		FWorldBuilderUnitEntry& Player = Catalog->Units.AddDefaulted_GetRef();
		Player.Id = PlayerSquad;
		Player.bIsForPlayer = true;
		Catalog->Units.AddDefaulted_GetRef().Id = EnemySquad;
		return *Catalog;
	}

	/** The mission editor's commands, with a transient catalog and a shared in-memory clipboard. */
	struct FBuilder
	{
		explicit FBuilder(const int32 Components = WorldBuilderLimits::SmallMapComponents)
			: Document(FWorldBuilderDocument::MakeNew(TEXT("Attack 27"), TEXT("Tester"), Components))
			  , Catalog(MakeCatalog())
		{
			Document->Header.Type = EWorldBuilderMapType::Mission;
			Editor.Begin(*Document, Catalog, [](FWorldBuilderEdit&&) {});
			Commands().UseClipboard(MakeShared<FWorldBuilderTriggerClipboard>(), Document);
		}

		FWorldBuilderTriggerEditor& Commands() { return Editor.GetTriggers(); }
		FWorldBuilderMission& Mission() { return Document->Mission; }

		int32 AddForce(const EGroup Type, const FVector2D& Position = FVector2D::ZeroVector, const int32 Repeats = OneWave)
		{
			constexpr int32 OneSquad = 1;
			FWorldBuilderGroup Group;
			Group.Type = Type;
			Group.Position = Position;
			Group.Repeats = Repeats;
			Group.FirstMinutes = Group.GetIsOwn() ? 0.f : Group.FirstMinutes;
			Group.Units.Add({Group.GetIsOwn() ? PlayerSquad : EnemySquad, OneSquad});
			return Document->AddGroup(MoveTemp(Group));
		}

		TSharedRef<FWorldBuilderDocument> Document;
		const UWorldBuilderCatalog& Catalog;
		FWorldBuilderMissionEditor Editor;
	};

	/** The match has no units in the region used for the count. */
	class FEmptyRegionWorld final : public IWorldBuilderTriggerWorld
	{
	public:
		virtual int32 CountUnitsIn(const int32, const EWorldBuilderTriggerSide) const override { return 0; }
		virtual int32 CountArrivals(const int32) const override { return 0; }
		virtual int32 CountLiving(const int32) const override { return 0; }
		virtual int32 GetObjectiveLeft(const int32) const override { return 0; }
		virtual int32 GetResource(const EWorldBuilderTriggerResource, const EWorldBuilderTriggerSide) const override { return 0; }
		virtual ERTSGameDifficulty GetDifficulty() const override { return ERTSGameDifficulty::Normal; }
		virtual bool GetIsBaseAttacked(const uint8) const override { return false; }
		virtual void Report(const FString&) override {}
		virtual int32 Execute(const int32, const int32, const FWorldBuilderStatement&) override { return INDEX_NONE; }
	};

	int32 RunCountInEmptyRegion(const TArray<FWorldBuilderTrigger>& Triggers)
	{
		constexpr int32 Seed = 27;
		constexpr float FirstLookSeconds = 0.5f;
		FEmptyRegionWorld World;
		FWorldBuilderTriggerRunner Runner(Triggers, World, Seed);
		Runner.Advance(FirstLookSeconds);
		return Runner.GetRuns(FirstLine);
	}

	void SetFixedCount(FWorldBuilderTriggerEditor& Commands, const int32 Threshold)
	{
		Commands.SelectStep(FirstLine);
		Commands.EditStatement(FText::FromString(TEXT("Set the fixed number")), [Threshold](FWorldBuilderStatement& Source)
		{
			Source.Value = Threshold;
		});
	}

	bool HasLoopSpeedWarning(const FBuilder& Builder)
	{
		return WorldBuilderTriggerCheck::Find(*Builder.Document, Builder.Catalog).ContainsByPredicate([](const FWorldBuilderTriggerIssue& Issue)
		{
			return Issue.TriggerId == TriggerId && Issue.Place.Index == FirstLine
				&& Issue.Short.ToString().Contains(TEXT("runs many times each second"));
		});
	}

	void FillToTriggerCount(FWorldBuilderMission& Mission, const int32 Count)
	{
		Mission.Triggers.Reserve(Count);
		while (Mission.Triggers.Num() < Count)
		{
			const int32 Id = Mission.Triggers.Num() + 1;
			Mission.Triggers.Add(MakeTrigger(Id, {}, {}));
		}
	}

	bool CopyTriggerTo(FBuilder& Source, FBuilder& Destination, const TSharedRef<FWorldBuilderTriggerClipboard>& Clipboard)
	{
		Source.Commands().UseClipboard(Clipboard, Source.Document);
		Source.Commands().SelectTrigger(TriggerId);
		if (not Source.Commands().Copy())
		{
			return false;
		}
		Destination.Commands().UseClipboard(Clipboard, Destination.Document);
		return Destination.Commands().Paste();
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack27TriggersNegativeUnitThresholdTest,
	"RTS.WorldBuilder.Attack27.TriggersNegativeUnitThreshold", WorldBuilderAttack27TriggersPrivate::Flags)

bool FWorldBuilderAttack27TriggersNegativeUnitThresholdTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack27TriggersPrivate;
	FBuilder Builder;
	FWorldBuilderPoint& Region = Builder.Mission().Points.AddDefaulted_GetRef();
	Region.Key = Builder.Document->TakeKey();
	Region.Shape = EWorldBuilderRegionShape::Circle;
	Region.HalfSize = FVector2D(WorldBuilderMissionLimits::NewRegionCm);
	FWorldBuilderStatement Count = MakeStatement(EKind::UnitsInRegion, Region.Key);
	Count.Compare = EWorldBuilderCompare::AtMost;
	Builder.Mission().Triggers = {MakeTrigger(TriggerId, {MakeStatement(EKind::MatchStarts)}, {MakeMessage(TEXT("Region is clear"))})};
	Builder.Mission().Triggers[FirstLine].Conditions = {Count};
	FWorldBuilderTriggerEditor& Commands = Builder.Commands();
	Commands.SelectTrigger(TriggerId);
	Commands.SelectStatement({ERole::Condition, FirstLine});
	if (not TestTrue(TEXT("The unit count accepts a fixed calculation"), Commands.AddStep(EField::Number, EKind::FixedNumber)))
	{
		return false;
	}
	constexpr int32 ZeroUnits = 0;
	constexpr int32 BelowZeroUnits = ZeroUnits - 1;
	constexpr int32 SingleRun = 1;
	constexpr int32 NoRuns = 0;
	SetFixedCount(Commands, ZeroUnits);
	TestEqual(TEXT("An empty region satisfies at most zero units"), RunCountInEmptyRegion(Builder.Mission().Triggers), SingleRun);
	SetFixedCount(Commands, BelowZeroUnits);
	TestEqual(TEXT("An empty region cannot satisfy at most minus one unit"), RunCountInEmptyRegion(Builder.Mission().Triggers), NoRuns);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack27TriggersEmptyWaitInEndlessLoopTest,
	"RTS.WorldBuilder.Attack27.TriggersEmptyWaitInEndlessLoop", WorldBuilderAttack27TriggersPrivate::Flags)

bool FWorldBuilderAttack27TriggersEmptyWaitInEndlessLoopTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack27TriggersPrivate;
	FBuilder Builder;
	const FWorldBuilderStatement Forever = MakeStatement(EKind::RepeatForever);
	const FWorldBuilderStatement Gift = MakeStatement(EKind::GiveResource);
	const FWorldBuilderStatement Start = MakeStatement(EKind::MatchStarts);
	const FWorldBuilderStatement EmptyWait = MakeStatement(EKind::WaitUntil);
	constexpr float OneSecond = 1.f;
	Builder.Mission().Triggers = {MakeTrigger(TriggerId, {Start}, MakeBlock(Forever, {Gift, MakeWait(OneSecond)}))};
	TestFalse(TEXT("A one second wait prevents the loop speed warning"), HasLoopSpeedWarning(Builder));
	Builder.Mission().Triggers[FirstLine].Actions = MakeBlock(Forever, {Gift});
	TestTrue(TEXT("A loop that gives resources without pausing gets a speed warning"), HasLoopSpeedWarning(Builder));
	FStatements Body = {Gift};
	Body.Append(MakeBlock(EmptyWait, {}));
	Builder.Mission().Triggers[FirstLine].Actions = MakeBlock(Forever, Body);
	TestTrue(TEXT("A wait with no conditions pauses nothing, so the loop still gets a speed warning"), HasLoopSpeedWarning(Builder));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack27TriggersBossTemplateCapacityTest,
	"RTS.WorldBuilder.Attack27.TriggersBossTemplateCapacity", WorldBuilderAttack27TriggersPrivate::Flags)

bool FWorldBuilderAttack27TriggersBossTemplateCapacityTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack27TriggersPrivate;
	constexpr int32 BossTemplateSize = 3;
	constexpr int32 ExactFit = WorldBuilderTriggerLimits::MaxTriggers - BossTemplateSize;
	for (const int32 Existing : {ExactFit, ExactFit + 1})
	{
		FBuilder Builder;
		Builder.AddForce(EGroup::AttackWave);
		FillToTriggerCount(Builder.Mission(), Existing);
		const bool bShouldFit = Existing == ExactFit;
		const FString Context = FString::Printf(TEXT("With %d trigger slots free, "), WorldBuilderTriggerLimits::MaxTriggers - Existing);
		TestEqual(Context + TEXT("the picker offers the three-trigger template only when all three fit"),
		          Builder.Commands().GetHasRoomForTemplate(ETemplate::BossWave), bShouldFit);
		TestEqual(Context + TEXT("adding the template succeeds only when all three fit"), Builder.Commands().AddTemplate(ETemplate::BossWave),
		          bShouldFit);
		const int32 ExpectedCount = bShouldFit ? WorldBuilderTriggerLimits::MaxTriggers : Existing;
		TestEqual(Context + TEXT("the template is installed whole or leaves the list alone"), Builder.Mission().Triggers.Num(), ExpectedCount);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack27TriggersRepeatingTemplateUsesOneShotWaveTest,
	"RTS.WorldBuilder.Attack27.TriggersRepeatingTemplateUsesOneShotWave", WorldBuilderAttack27TriggersPrivate::Flags)

bool FWorldBuilderAttack27TriggersRepeatingTemplateUsesOneShotWaveTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack27TriggersPrivate;
	FBuilder Builder;
	constexpr int32 AlreadyRepeats = 2;
	Builder.AddForce(EGroup::AttackWave, FVector2D::ZeroVector, AlreadyRepeats);
	const int32 SingleWaveKey = Builder.AddForce(EGroup::AttackWave);
	if (not TestTrue(TEXT("The repeating-wave template is added"), Builder.Commands().AddTemplate(ETemplate::RepeatingWaves)))
	{
		return false;
	}
	const FWorldBuilderStatement Send = FindAction(Builder.Mission().Triggers.Last(), EKind::SendForce);
	TestEqual(TEXT("The template sends the wave configured to arrive once per call"), Send.TargetKey, SingleWaveKey);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack27TriggersProtectRejectsReinforcementsTest,
	"RTS.WorldBuilder.Attack27.TriggersProtectRejectsReinforcements", WorldBuilderAttack27TriggersPrivate::Flags)

bool FWorldBuilderAttack27TriggersProtectRejectsReinforcementsTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack27TriggersPrivate;
	FBuilder Builder;
	Builder.Mission().Objectives.AddDefaulted();
	constexpr int32 FirstObjective = 0;
	constexpr double ForceSeparationCm = 3000.0;
	constexpr float ArrivalMinutes = 4.f;
	const FVector2D StartedAt = FVector2D::ZeroVector;
	const FVector2D ArrivesAt(ForceSeparationCm, 0.0);
	const int32 StartForce = Builder.AddForce(EGroup::Own, StartedAt);
	const int32 LateForce = Builder.AddForce(EGroup::Own, ArrivesAt);
	FWorldBuilderStatement When = MakeStatement(EKind::TimePassed);
	When.Minutes = ArrivalMinutes;
	Builder.Mission().Triggers = {MakeTrigger(TriggerId, {When}, {MakeStatement(EKind::SendForce, LateForce)})};
	Builder.Editor.SelectObjective(FirstObjective);
	Builder.Editor.SetObjectiveKind(EWorldBuilderObjectiveKind::Protect);
	Builder.Editor.PressObjective(StartedAt, nullptr);
	TestTrue(TEXT("A player force that stands on the map is a valid Protect target"),
	         Builder.Mission().Objectives[FirstObjective].Targets.Contains(StartForce));
	Builder.Editor.PressObjective(ArrivesAt, nullptr);
	TestFalse(TEXT("A player force sent four minutes later cannot be picked as a starting Protect target"),
	          Builder.Mission().Objectives[FirstObjective].Targets.Contains(LateForce));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack27TriggersMapPickerSkipsIneligibleForcesTest,
	"RTS.WorldBuilder.Attack27.TriggersMapPickerSkipsIneligibleForces", WorldBuilderAttack27TriggersPrivate::Flags)

bool FWorldBuilderAttack27TriggersMapPickerSkipsIneligibleForcesTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack27TriggersPrivate;
	constexpr int32 OnlyEligible = 1;
	for (const int32 Components : {WorldBuilderLimits::SmallMapComponents, WorldBuilderLimits::LargeMapComponents})
	{
		FBuilder Builder(Components);
		const double NearEdge = Builder.Document->Header.GetHalfExtentCm() - WorldBuilderMissionLimits::EdgeMarginCm;
		const FVector2D Corner(NearEdge, NearEdge);
		Builder.AddForce(EGroup::Guard, Corner);
		const int32 Wave = Builder.AddForce(EGroup::AttackWave, Corner);
		Builder.Mission().Triggers = {MakeTrigger(TriggerId, {MakeStatement(EKind::MatchStarts)}, {MakeStatement(EKind::SendForce)})};
		const TArray<FWorldBuilderTriggerChoice> Choices = WorldBuilderTriggerChoices::List(*Builder.Document, Builder.Catalog, EField::Force);
		TestTrue(TEXT("The wave is the only eligible force at the corner"), Choices.Num() == OnlyEligible && Choices[FirstLine].Key == Wave);
		FWorldBuilderTriggerEditor& Commands = Builder.Commands();
		Commands.SelectTrigger(TriggerId);
		Commands.SelectStatement({ERole::Action, FirstLine});
		Commands.StartPick(EField::Force);
		Commands.Press(Corner, nullptr);
		const FWorldBuilderStatement* const Line = Commands.GetLine();
		TestEqual(FString::Printf(TEXT("A click on the shared marker on the %d-component map picks the eligible wave"), Components),
		          Line ? Line->TargetKey : INDEX_NONE, Wave);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack27TriggersClipboardSourceIdReuseTest,
	"RTS.WorldBuilder.Attack27.TriggersClipboardSourceIdReuse", WorldBuilderAttack27TriggersPrivate::Flags)

bool FWorldBuilderAttack27TriggersClipboardSourceIdReuseTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack27TriggersPrivate;
	constexpr int32 OriginalVariable = 1;
	constexpr bool bFinal = true;
	const FString ReplacementName(TEXT("Reinforcements"));
	FBuilder Source;
	FBuilder Destination;
	Source.Mission().Variables = {{OriginalVariable, TEXT("Points"), EWorldBuilderVariableType::Number, 0}};
	Destination.Mission().Variables = {{OriginalVariable, TEXT("Points"), EWorldBuilderVariableType::YesNo, 0}};
	Source.Mission().Triggers = {MakeTrigger(TriggerId, {MakeStatement(EKind::MatchStarts)}, {MakeStatement(EKind::SetVariable, OriginalVariable)})};
	const TSharedRef<FWorldBuilderTriggerClipboard> Clipboard = MakeShared<FWorldBuilderTriggerClipboard>();
	if (not TestTrue(TEXT("The point counter can be copied over"), CopyTriggerTo(Source, Destination, Clipboard)))
	{
		return false;
	}
	const int32 CopiedPoints = FindAction(Destination.Mission().Triggers.Last(), EKind::SetVariable).VariableId;
	TestTrue(TEXT("The point counter was copied into a new variable"), CopiedPoints != INDEX_NONE && CopiedPoints != OriginalVariable);
	FWorldBuilderTriggerEditor& Commands = Source.Commands();
	Commands.UseClipboard(Clipboard, Source.Document);
	Commands.SelectVariable(OriginalVariable);
	if (not TestTrue(TEXT("The source author replaces the old counter"), Commands.DeleteSelected() && Commands.AddVariable()))
	{
		return false;
	}
	Commands.Rename(ReplacementName, bFinal);
	const int32 ReplacementId = Source.Mission().Variables.Last().Id;
	Commands.SelectTrigger(TriggerId);
	Commands.SelectStatement({ERole::Action, FirstLine});
	Commands.EditStatement(FText::FromString(TEXT("Choose the new counter")), [ReplacementId](FWorldBuilderStatement& Line)
	{
		Line.VariableId = ReplacementId;
	});
	if (not TestTrue(TEXT("The trigger using the replacement counter can be copied over"), CopyTriggerTo(Source, Destination, Clipboard)))
	{
		return false;
	}
	const int32 CopiedReinforcements = FindAction(Destination.Mission().Triggers.Last(), EKind::SetVariable).VariableId;
	const FWorldBuilderVariable* const Variable = WorldBuilderVariables::Find(Destination.Mission().Variables, CopiedReinforcements);
	TestTrue(TEXT("The second pasted trigger uses the new counter instead of changing the old point counter"),
	         Variable && Variable->Name.Equals(ReplacementName, ESearchCase::CaseSensitive) && CopiedReinforcements != CopiedPoints);
	return true;
}

#endif
