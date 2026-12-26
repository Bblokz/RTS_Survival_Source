// Copyright (C) Bas Blokzijl - All rights reserved.

// The statements about strikes, orders, health, the enemy base, the clock, the music and marks, without a level.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include <limits>

#include "RTS_Survival/WorldBuilder/Document/WorldBuilderStatementTable.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderBlocks.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderNumbers.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderTriggerFile.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderHistory.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderMissionEditor.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderStatementTexts.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderTriggerCheck.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderShownActions.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderTriggerEffects.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderTriggerRunner.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderWaitingAttack.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"
#include "WorldBuilderTriggerTestParts.h"

namespace WorldBuilderActionTestsPrivate
{
	using namespace WorldBuilderTriggerTestParts;
	using EKind = EWorldBuilderStatementKind;
	using EField = EWorldBuilderField;
	using ESide = EWorldBuilderTriggerSide;

	constexpr int32 RegionKey = 11;
	constexpr int32 ForceKey = 12;
	constexpr int32 Seed = 1945;
	constexpr float LookSeconds = 2.f;
	const FName SomeUnit(TEXT("test_unit"));

	// Everything that came with list 4, in the order of the enum.
	constexpr EKind First = EKind::CallStrike;
	constexpr EKind Last = EKind::SquadIsInBuilding;

	/** A match of which the test decides what the new questions find. */
	class FActionWorld final : public IWorldBuilderTriggerWorld
	{
	public:
		int32 Arrivals = 1;
		int32 Units = 0;
		int32 UnitsOfKind = 0;
		float Percent = 100.f;
		bool bIsFighting = false;
		bool bHoldsCrane = false;
		bool bIsInBuilding = false;
		// What a question is about; any other side, unit or target finds nothing.
		ESide Side = ESide::Enemy;
		TArray<FWorldBuilderStatement> Done;
		int32 LastSent = INDEX_NONE;

		virtual int32 CountUnitsIn(int32, ESide) const override { return 0; }
		virtual int32 CountArrivals(int32) const override { return Arrivals; }
		virtual int32 CountLiving(int32) const override { return 1; }
		virtual int32 GetObjectiveLeft(int32) const override { return 1; }
		virtual int32 GetResource(EWorldBuilderTriggerResource, ESide) const override { return 0; }
		virtual ERTSGameDifficulty GetDifficulty() const override { return ERTSGameDifficulty::Normal; }
		virtual bool GetIsBaseAttacked(uint8) const override { return false; }
		virtual int32 CountUnitsOf(const ESide Asked) const override { return Asked == Side ? Units : 0; }
		virtual int32 CountUnitsOfKind(const ESide Asked, const FName Unit) const override
		{
			return Asked == Side && Unit == SomeUnit ? UnitsOfKind : 0;
		}
		virtual float GetPercentLeft(const int32 Key) const override { return Key == ForceKey ? Percent : 100.f; }
		virtual bool GetIsFighting(const int32 Key) const override { return Key == ForceKey && bIsFighting; }
		virtual bool GetHoldsCrane(const int32 Key, const ESide Asked) const override
		{
			return Key == RegionKey && Asked == Side && bHoldsCrane;
		}
		virtual bool GetHasSquadInBuilding(const int32 Key, const ESide Asked) const override
		{
			return Key == RegionKey && Asked == Side && bIsInBuilding;
		}
		virtual void Report(const FString&) override {}
		virtual int32 Execute(int32, int32, const FWorldBuilderStatement& Statement) override
		{
			Done.Add(Statement);
			return Statement.Kind == EKind::CreateUnits ? --LastSent : INDEX_NONE;
		}
	};

	FWorldBuilderStatement MakeAbout(const EKind Kind, const int32 Key)
	{
		FWorldBuilderStatement Statement = MakeStatement(Kind, Key);
		Statement.Side = ESide::Enemy;
		Statement.UnitId = SomeUnit;
		return Statement;
	}

	/** @return Whether a trigger with this condition runs at the start. */
	bool GetHolds(FActionWorld& World, const FWorldBuilderStatement& Condition)
	{
		FWorldBuilderTrigger Trigger = MakeTrigger(1, {MakeStatement(EKind::MatchStarts)}, {MakeStatement(EKind::WinMatch)});
		Trigger.Conditions = {Condition};
		FWorldBuilderTriggerRunner Runner({Trigger}, World, Seed);
		Runner.Advance(LookSeconds);
		return Runner.GetRuns(0) > 0;
	}

	/** @return The runs of a repeating trigger after each look; the change sets up the world before it. */
	TArray<int32> Watch(const FWorldBuilderStatement& Event, const TArray<bool>& Looks,
	                    const TFunctionRef<void(FActionWorld&, bool)> Change)
	{
		FWorldBuilderTrigger Trigger = MakeTrigger(1, {Event}, {MakeStatement(EKind::WinMatch)});
		Trigger.MaxRuns = WorldBuilderTriggerLimits::NoMaxRuns;
		Trigger.PauseSeconds = WorldBuilderTriggerLimits::MinPauseSeconds;
		FActionWorld World;
		FWorldBuilderTriggerRunner Runner({Trigger}, World, Seed);
		TArray<int32> Runs;
		for (const bool bNow : Looks)
		{
			Change(World, bNow);
			Runner.Advance(LookSeconds);
			Runs.Add(Runner.GetRuns(0));
		}
		return Runs;
	}

	/** A map with a region, a wave and two objectives; the second one counts time. */
	FWorldBuilderMission MakeActionMission()
	{
		FWorldBuilderMission Mission;
		FWorldBuilderPoint& Region = Mission.Points.AddDefaulted_GetRef();
		Region.Key = RegionKey;
		Region.Shape = EWorldBuilderRegionShape::Circle;
		Region.HalfSize = FVector2D(1000.0, 1000.0);
		Region.Position = FVector2D(9000.0, 9000.0);
		FWorldBuilderGroup& Wave = Mission.Groups.AddDefaulted_GetRef();
		Wave.Key = ForceKey;
		Wave.Type = EWorldBuilderGroupType::AttackWave;
		Mission.Objectives.SetNum(2);
		Mission.Objectives[1].Kind = EWorldBuilderObjectiveKind::Survive;
		return Mission;
	}

	/** @return Whether the bytes were read without a problem. */
	bool ReadBack(FWorldBuilderMission& Written, FWorldBuilderMission& OutRead)
	{
		TArray<uint8> Bytes;
		FMemoryWriter Writer(Bytes);
		WorldBuilderTriggerFile::Serialize(Writer, Written);
		OutRead = MakeActionMission();
		FMemoryReader Reader(Bytes);
		WorldBuilderTriggerFile::Serialize(Reader, OutRead);
		return not Reader.IsError() && Reader.AtEnd();
	}

	/** A document for the check, with one trigger that waits for the start of the match. */
	struct FCheckBench
	{
		TSharedRef<FWorldBuilderDocument> Document =
			FWorldBuilderDocument::MakeNew(TEXT("Unit test"), TEXT("Test"), WorldBuilderLimits::SmallMapComponents);
		const UWorldBuilderCatalog& Catalog = *NewObject<UWorldBuilderCatalog>(GetTransientPackage());

		FCheckBench()
		{
			Document->Header.Type = EWorldBuilderMapType::Mission;
			Document->Mission = MakeActionMission();
		}

		/** @return How many errors the lines have, and how many pieces of advice. */
		FIntPoint Judge(const TArray<FWorldBuilderStatement>& Actions, const TArray<FWorldBuilderStatement>& Conditions = {},
		                const EKind Event = EKind::MatchStarts)
		{
			FWorldBuilderTrigger Trigger = MakeTrigger(1, {MakeStatement(Event, ForceKey)}, Actions);
			Trigger.Conditions = Conditions;
			Document->Mission.Triggers = {Trigger};
			FIntPoint Found = FIntPoint::ZeroValue;
			for (const FWorldBuilderTriggerIssue& Each : WorldBuilderTriggerCheck::Find(*Document, Catalog))
			{
				const bool bIsAboutLine = Each.TriggerId == 1 && Each.Place.Index != INDEX_NONE;
				Found.X += bIsAboutLine && Each.Issue.bIsError ? 1 : 0;
				Found.Y += bIsAboutLine && not Each.Issue.bIsError ? 1 : 0;
			}
			return Found;
		}
	};

	const FIntPoint Good(0, 0);
	const FIntPoint OneError(1, 0);
	const FIntPoint OneAdvice(0, 1);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderActionConditionTest, "RTS.WorldBuilder.ActionConditions",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderActionConditionTest::RunTest(const FString&)
{
	using namespace WorldBuilderActionTestsPrivate;
	FActionWorld World;
	const auto AskCount = [&World](const EKind Kind, const EWorldBuilderCompare Compare, const int32 Number, const ESide Side)
	{
		FWorldBuilderStatement Asked = MakeAbout(Kind, INDEX_NONE);
		Asked.Compare = Compare;
		Asked.Number = Number;
		Asked.Side = Side;
		return GetHolds(World, Asked);
	};
	World.Units = 5;
	World.UnitsOfKind = 2;
	for (const EKind Kind : {EKind::SideHasUnits, EKind::SideHasKind})
	{
		const int32 There = Kind == EKind::SideHasUnits ? 5 : 2;
		TestTrue(TEXT("At least as many as there are"), AskCount(Kind, EWorldBuilderCompare::AtLeast, There, ESide::Enemy));
		TestFalse(TEXT("Not one more"), AskCount(Kind, EWorldBuilderCompare::AtLeast, There + 1, ESide::Enemy));
		TestTrue(TEXT("Exactly"), AskCount(Kind, EWorldBuilderCompare::Exactly, There, ESide::Enemy));
		TestFalse(TEXT("At most one less"), AskCount(Kind, EWorldBuilderCompare::AtMost, There - 1, ESide::Enemy));
		TestTrue(TEXT("The other side has none"), AskCount(Kind, EWorldBuilderCompare::Exactly, 0, ESide::Players));
	}

	FWorldBuilderStatement Weak = MakeAbout(EKind::TargetIsWeakened, ForceKey);
	Weak.Percent = 50;
	World.Percent = 50.f;
	TestFalse(TEXT("Exactly half is not less than half"), GetHolds(World, Weak));
	World.Percent = 49.f;
	TestTrue(TEXT("Less than half is left"), GetHolds(World, Weak));
	World.Arrivals = 0;
	TestFalse(TEXT("What has not come yet is not weak"), GetHolds(World, Weak));
	World.Arrivals = 1;

	const auto TestSwitch = [this, &World](const TCHAR* const What, const EKind Kind, const int32 Key, bool& bSwitch)
	{
		FWorldBuilderStatement Asked = MakeAbout(Kind, Key);
		TestFalse(What, GetHolds(World, Asked));
		bSwitch = true;
		TestTrue(What, GetHolds(World, Asked));
		Asked.bIsNegated = true;
		TestFalse(What, GetHolds(World, Asked));
	};
	TestSwitch(TEXT("A force fights"), EKind::TargetIsFighting, ForceKey, World.bIsFighting);
	TestSwitch(TEXT("A side holds the crane"), EKind::CraneIsHeld, RegionKey, World.bHoldsCrane);
	TestSwitch(TEXT("A squad is in a building"), EKind::SquadIsInBuilding, RegionKey, World.bIsInBuilding);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderActionEventTest, "RTS.WorldBuilder.ActionEvents",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderActionEventTest::RunTest(const FString&)
{
	using namespace WorldBuilderActionTestsPrivate;
	const TArray<bool> Looks = {false, true, true, false, true};
	const TArray<int32> OnEachChange = {0, 1, 1, 1, 2};
	FWorldBuilderStatement Weak = MakeAbout(EKind::TargetWeakened, ForceKey);
	Weak.Percent = 50;
	TestTrue(TEXT("Less than half is left, and again after a repair"), OnEachChange == Watch(Weak, Looks,
	         [](FActionWorld& World, const bool bNow) { World.Percent = bNow ? 20.f : 80.f; }));
	TestTrue(TEXT("A fight begins"), OnEachChange == Watch(MakeAbout(EKind::TargetFights, ForceKey), Looks,
	         [](FActionWorld& World, const bool bNow) { World.bIsFighting = bNow; }));
	TestTrue(TEXT("The crane is taken"), OnEachChange == Watch(MakeAbout(EKind::CraneTaken, RegionKey), Looks,
	         [](FActionWorld& World, const bool bNow) { World.bHoldsCrane = bNow; }));
	TestTrue(TEXT("A squad enters a building"), OnEachChange == Watch(MakeAbout(EKind::SquadEntersBuilding, RegionKey), Looks,
	         [](FActionWorld& World, const bool bNow) { World.bIsInBuilding = bNow; }));
	const TArray<int32> OnEachLoss = {0, 0, 0, 1, 1};
	TestTrue(TEXT("The last unit falls"), OnEachLoss == Watch(MakeAbout(EKind::SideLostAll, INDEX_NONE), Looks,
	         [](FActionWorld& World, const bool bNow) { World.Units = bNow ? 3 : 0; }));
	TestTrue(TEXT("A side that never had units has not lost them"), Watch(MakeAbout(EKind::SideLostAll, INDEX_NONE), Looks,
	         [](FActionWorld&, bool) {}).Last() == 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderActionRunTest, "RTS.WorldBuilder.ActionRuns",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderActionRunTest::RunTest(const FString&)
{
	using namespace WorldBuilderActionTestsPrivate;
	TArray<FWorldBuilderStatement> Actions;
	for (const FWorldBuilderStatementInfo& Info : WorldBuilderStatements::GetAll())
	{
		if (Info.Role == EWorldBuilderStatementRole::Action && Info.Kind >= First && Info.Kind <= Last)
		{
			FWorldBuilderStatement Action = MakeStatement(Info.Kind);
			WorldBuilderStatements::ForEachKey(Action, [](const EField Field, int32& Key)
			{
				Key = Field == EField::Objective ? 1 : (Field == EField::Place ? RegionKey : ForceKey);
			});
			Action.UnitId = SomeUnit;
			Action.Text = TEXT("Words");
			Actions.Add(Action);
		}
	}
	constexpr int32 NewActions = 18;
	TestEqual(TEXT("Every new action"), Actions.Num(), NewActions);
	FActionWorld World;
	FWorldBuilderTriggerRunner Runner({MakeTrigger(1, {MakeStatement(EKind::MatchStarts)}, Actions)}, World, Seed);
	Runner.Advance(LookSeconds);
	TestTrue(TEXT("The match gets each of them as it stands in the map"), World.Done == Actions);

	FWorldBuilderStatement Create = MakeStatement(EKind::CreateUnits, RegionKey);
	Create.UnitId = SomeUnit;
	FWorldBuilderStatement Retreat = MakeStatement(EKind::OrderRetreat, RegionKey);
	Retreat.TargetKey = WorldBuilderFields::JustCreated;
	FWorldBuilderStatement DigIn = MakeStatement(EKind::OrderDigIn);
	DigIn.TargetKey = WorldBuilderFields::JustCreated;
	World.Done.Reset();
	FWorldBuilderTriggerRunner Orders({MakeTrigger(1, {MakeStatement(EKind::MatchStarts)}, {DigIn, Create, Retreat, DigIn})}, World, Seed);
	Orders.Advance(LookSeconds);
	const bool bIsGiven = World.Done.Num() == 3 && World.Done[1].Kind == EKind::OrderRetreat && World.Done[2].Kind == EKind::OrderDigIn;
	TestTrue(TEXT("Nobody gets an order before there are units"), bIsGiven);
	TestTrue(TEXT("Both orders go to the units just created"), bIsGiven && World.Done[1].TargetKey == World.LastSent
	         && World.Done[2].TargetKey == World.LastSent);

	FWorldBuilderGivenOrder Digging;
	Digging.Kind = EWorldBuilderUnitOrder::DigIn;
	const FWorldBuilderWaitingAttack Waiting(FWorldBuilderSentUnits(), Digging);
	TestTrue(TEXT("The order waits for them"), Waiting.GetOrder().Kind == EWorldBuilderUnitOrder::DigIn);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderActionFileTest, "RTS.WorldBuilder.ActionFile",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderActionFileTest::RunTest(const FString&)
{
	using namespace WorldBuilderActionTestsPrivate;
	int32 Changed = 0;
	for (const FWorldBuilderStatementInfo& Info : WorldBuilderStatements::GetAll())
	{
		for (const FWorldBuilderFieldInfo& Field : Info.Fields)
		{
			if (WorldBuilderFields::GetType(Field.Field) != EWorldBuilderFieldType::Choice)
			{
				continue;
			}
			for (int32 Choice = 0; Choice < WorldBuilderFields::GetChoiceCount(Field.Field); ++Choice)
			{
				const uint8 Value = static_cast<uint8>(Choice);
				const bool bIsForEnemy = Field.bOnlyPlayers && Value == static_cast<uint8>(ESide::Enemy);
				// Only what a line searches can be of either side.
				const bool bIsImpossible = Field.Field == EField::Side && (bIsForEnemy || Value == static_cast<uint8>(ESide::Everybody));
				if (bIsImpossible || not WorldBuilderFields::GetIsChoice(Field.Field, Choice))
				{
					continue;
				}
				FWorldBuilderStatement Statement = WorldBuilderStatements::Make(Info.Kind);
				Statement.SetChoice(Field.Field, Value);
				FWorldBuilderMission Mission = MakeActionMission();
				FWorldBuilderTrigger Trigger = MakeTrigger(1, {}, {});
				if (Info.Role == EWorldBuilderStatementRole::Number)
				{
					FWorldBuilderStatement& Gift = Trigger.Actions.Add_GetRef(MakeStatement(EKind::GiveResource));
					WorldBuilderNumbers::Add(Gift, EField::Amount, {EField::Amount, EWorldBuilderOperation::Plus, Statement});
				}
				else if (WorldBuilderBlocks::GetIsOpener(Info.Kind))
				{
					Trigger.Actions = WorldBuilderBlocks::MakeEmpty(Info.Kind);
					Trigger.Actions[0] = Statement;
				}
				else
				{
					Trigger.GetStatements(Info.Role).Add(Statement);
				}
				Mission.Triggers = {Trigger};
				FWorldBuilderMission Loaded;
				const bool bIsBlock = Field.Field == EField::Needs;
				const bool bIsSame = bIsBlock || (ReadBack(Mission, Loaded) && Loaded.Triggers == Mission.Triggers);
				Changed += bIsSame ? 0 : 1;
				const bool bHasName = not WorldBuilderStatementTexts::GetChoiceName(Field.Field, Value).IsEmpty();
				TestTrue(FString::Printf(TEXT("%s %d has a name"), *Info.Name.ToString(), Choice), bHasName);
			}
		}
	}
	TestEqual(TEXT("Every choice comes back from the file"), Changed, 0);

	const auto GetNeedsNewGame = [](const FWorldBuilderStatement& Action)
	{
		FWorldBuilderMission Mission = MakeActionMission();
		Mission.Triggers = {MakeTrigger(1, {}, {Action})};
		return WorldBuilderTriggers::GetNeedsNewGame(Mission);
	};
	FWorldBuilderStatement Mark = MakeStatement(EKind::MarkPlace, RegionKey);
	TestFalse(TEXT("The mark that maps had before fits every game"), GetNeedsNewGame(Mark));
	Mark.Icon = EWorldBuilderMarkIcon::Convoy;
	TestTrue(TEXT("Another icon does not"), GetNeedsNewGame(Mark));
	FWorldBuilderStatement Spoken = MakeStatement(EKind::PlayLine);
	TestFalse(TEXT("Nor does a line from before need a new game"), GetNeedsNewGame(Spoken));
	Spoken.Line = EWorldBuilderTriggerLine::RadixiteFull;
	TestTrue(TEXT("A new line does"), GetNeedsNewGame(Spoken));
	TestTrue(TEXT("And so does a new statement"), GetNeedsNewGame(MakeStatement(EKind::StopMusic)));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderActionDamageTest, "RTS.WorldBuilder.ActionDamage",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderActionDamageTest::RunTest(const FString&)
{
	using namespace WorldBuilderActionTestsPrivate;
	FWorldBuilderStatement Income = MakeStatement(EKind::SetEnemyIncome);
	Income.Percent = 1000000;
	FWorldBuilderStatement Limit = MakeStatement(EKind::SetEnemyArmyLimit);
	Limit.Number = -7;
	FWorldBuilderStatement Clock = MakeStatement(EKind::ShowCountdown);
	Clock.Seconds = std::numeric_limits<float>::infinity();
	Clock.Text = FString::ChrN(WorldBuilderTriggerLimits::MaxMessageLength, TEXT('x'));
	FWorldBuilderStatement Planes = MakeStatement(EKind::FlyInUnits, RegionKey);
	Planes.Side = ESide::Enemy;
	Planes.Number = 100000;
	FWorldBuilderMission Mission = MakeActionMission();
	Mission.Triggers = {MakeTrigger(1, {}, {Income, Limit, Clock, Planes, MakeStatement(EKind::MarkPlace, 999)})};
	FWorldBuilderMission Loaded;
	if (not TestTrue(TEXT("Odd values are no reason to refuse a map"), ReadBack(Mission, Loaded) && Loaded.Triggers.Num() == 1))
	{
		return false;
	}
	const TArray<FWorldBuilderStatement>& Actions = Loaded.Triggers[0].Actions;
	TestEqual(TEXT("The enemy does not get rich"), Actions[0].Percent, static_cast<int32>(WorldBuilderTriggerLimits::MaxIncomePercent));
	TestEqual(TEXT("No limit below zero"), Actions[1].Number, 0);
	TestTrue(TEXT("The time is a real one"), FMath::IsFinite(Actions[2].Seconds) && Actions[2].Seconds > 0.f);
	TestEqual(TEXT("The words fit on the clock"), Actions[2].Text.Len(), WorldBuilderStatements::GetMaxTextLength(EKind::ShowCountdown));
	TestTrue(TEXT("Planes only fly for the players"), Actions[3].Side == ESide::Players);
	TestTrue(TEXT("Not too many units"), Actions[3].Number <= WorldBuilderTriggerLimits::MaxCreatedUnits);
	TestEqual(TEXT("A place that is not on the map is empty"), Actions[4].PointKey, static_cast<int32>(INDEX_NONE));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderActionCheckTest, "RTS.WorldBuilder.ActionCheck",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderActionCheckTest::RunTest(const FString&)
{
	using namespace WorldBuilderActionTestsPrivate;
	FCheckBench Bench;
	const auto WithTarget = [](const EKind Kind, const int32 Target)
	{
		FWorldBuilderStatement Statement = MakeStatement(Kind, RegionKey);
		Statement.TargetKey = Target;
		return Statement;
	};
	const auto TestJudged = [this](const TCHAR* const What, const FIntPoint& Found, const FIntPoint& Expected)
	{
		TestTrue(FString::Printf(TEXT("%s: %d errors, %d advice"), What, Found.X, Found.Y), Found == Expected);
	};
	TestJudged(TEXT("A strike without a place"), Bench.Judge({MakeStatement(EKind::CallStrike)}), OneError);
	TestJudged(TEXT("A strike"), Bench.Judge({MakeStatement(EKind::CallStrike, RegionKey)}), Good);
	TestJudged(TEXT("Time for an objective without a clock"), Bench.Judge({MakeStatement(EKind::AddObjectiveTime, 0)}), OneError);
	TestJudged(TEXT("Time for one to survive"), Bench.Judge({MakeStatement(EKind::AddObjectiveTime, 1)}), Good);
	TestJudged(TEXT("Income without a base"), Bench.Judge({MakeStatement(EKind::SetEnemyIncome)}), OneAdvice);
	TestJudged(TEXT("A limit without a base"), Bench.Judge({MakeStatement(EKind::SetEnemyArmyLimit)}), OneAdvice);
	Bench.Document->Mission.EnemyAI.bHasBase = true;
	TestJudged(TEXT("Income of a base"), Bench.Judge({MakeStatement(EKind::SetEnemyIncome)}), Good);
	TestJudged(TEXT("A clock without words"), Bench.Judge({MakeStatement(EKind::ShowCountdown)}), OneError);
	TestJudged(TEXT("No clock to remove"), Bench.Judge({MakeStatement(EKind::HideCountdown)}), OneAdvice);
	TestJudged(TEXT("No music to stop"), Bench.Judge({MakeStatement(EKind::StopMusic)}), OneAdvice);
	TestJudged(TEXT("Music and back"), Bench.Judge({MakeStatement(EKind::PlayMusic), MakeStatement(EKind::StopMusic)}), Good);
	TestJudged(TEXT("No mark to remove"), Bench.Judge({MakeStatement(EKind::UnmarkTarget, ForceKey)}), OneAdvice);
	TestJudged(TEXT("A mark and its end"), Bench.Judge({
		MakeStatement(EKind::MarkTarget, ForceKey), MakeStatement(EKind::UnmarkTarget, ForceKey)
	}), Good);
	for (const EKind Order : {EKind::OrderRetreat, EKind::OrderDigIn})
	{
		TestJudged(TEXT("An order to units that nobody created"), Bench.Judge({WithTarget(Order, WorldBuilderFields::JustCreated)}), OneAdvice);
		TestJudged(TEXT("An order to a force"), Bench.Judge({WithTarget(Order, ForceKey)}), Good);
		TestJudged(TEXT("An order to what is gone"), Bench.Judge({WithTarget(Order, WorldBuilderFields::Cause)}, {}, EKind::TargetDestroyed),
		           OneAdvice);
	}
	Bench.Document->Mission.Groups[0].bGoToPlayerBase = false;
	TestJudged(TEXT("The route of a force that stays"), Bench.Judge({MakeStatement(EKind::ShowRoute, ForceKey)}), OneError);
	Bench.Document->Mission.Groups[0].Route.AddDefaulted_GetRef().Position = FVector2D(5000.0, 0.0);
	TestJudged(TEXT("The route of a force with a stop"), Bench.Judge({MakeStatement(EKind::ShowRoute, ForceKey)}), Good);

	const TArray<FWorldBuilderStatement> Win = {MakeStatement(EKind::WinMatch)};
	FWorldBuilderStatement Units = MakeStatement(EKind::SideHasUnits);
	Units.Compare = EWorldBuilderCompare::AtLeast;
	Units.Number = 0;
	TestJudged(TEXT("At least nothing"), Bench.Judge(Win, {Units}), OneAdvice);
	TestJudged(TEXT("No crane in the region"), Bench.Judge(Win, {MakeStatement(EKind::CraneIsHeld, RegionKey)}), OneError);
	FWorldBuilderObject& Crane = Bench.Document->Objects.AddDefaulted_GetRef();
	Crane.CatalogId = TEXT("supply_crane");
	Crane.Position = Bench.Document->Mission.Points[0].Position;
	TestJudged(TEXT("A crane in the region"), Bench.Judge(Win, {MakeStatement(EKind::CraneIsHeld, RegionKey)}), Good);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderActionTextTest, "RTS.WorldBuilder.ActionTexts",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderActionTextTest::RunTest(const FString&)
{
	using namespace WorldBuilderActionTestsPrivate;
	FCheckBench Bench;
	Bench.Document->Mission.Points[0].Name = TEXT("The bridge");
	const auto TestLine = [this, &Bench](const EKind Kind, const int32 Point, const int32 Target, const TCHAR* const Expected)
	{
		FWorldBuilderStatement Statement = MakeStatement(Kind, Point);
		Statement.TargetKey = Target;
		const FString Line = WorldBuilderStatementTexts::GetSentence(*Bench.Document, Bench.Catalog, Statement).ToString();
		TestTrue(FString::Printf(TEXT("%s: %s"), Expected, *Line), Line.Equals(Expected, ESearchCase::CaseSensitive));
	};
	constexpr int32 Cause = WorldBuilderFields::Cause;
	TestLine(EKind::DestroyTarget, INDEX_NONE, Cause, TEXT("Destroy the unit that set this off"));
	TestLine(EKind::PingPlace, Cause, INDEX_NONE, TEXT("Flash the place of the unit that set this off on the minimap"));
	TestLine(EKind::OrderDigIn, INDEX_NONE, WorldBuilderFields::JustCreated, TEXT("The units just created: dig in"));
	// The words of the player stay as they are.
	TestLine(EKind::PingPlace, RegionKey, INDEX_NONE, TEXT("Flash The bridge on the minimap"));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderActionShownTest, "RTS.WorldBuilder.ActionShown",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderActionShownTest::RunTest(const FString&)
{
	using namespace WorldBuilderActionTestsPrivate;
	for (const EKind Kind : {EKind::ShowCountdown, EKind::HideCountdown, EKind::PlayMusic, EKind::StopMusic, EKind::MarkTarget,
	                         EKind::SetObjectiveTitle, EKind::SetObjectiveDescription})
	{
		TestTrue(TEXT("Who comes later sees it too"), WorldBuilderTriggerEffects::GetIsShown(Kind)
		         && WorldBuilderTriggerEffects::GetStaysVisible(Kind));
	}
	for (const EKind Kind : {EKind::ShowReinforcements, EKind::ShowRoute, EKind::MoveCamera})
	{
		TestTrue(TEXT("Only for who is there"), WorldBuilderTriggerEffects::GetIsShown(Kind)
		         && not WorldBuilderTriggerEffects::GetStaysVisible(Kind));
	}
	TestFalse(TEXT("The host calls the strike"), WorldBuilderTriggerEffects::GetIsShown(EKind::CallStrike));

	constexpr bool bStays = true;
	constexpr bool bIsFromHost = true;
	FWorldBuilderShownActions Host;
	FWorldBuilderShownReader Player;
	int32 Shown = 0;
	const auto Read = [&Host, &Player, &Shown]
	{
		Player.Read(Host.GetAll(), bIsFromHost, [&Shown](const FWorldBuilderShownAction&, bool) { ++Shown; });
	};
	Host.Add(1, 0, bStays, 0.0, {7, 60});
	Host.Add(2, 0, not bStays, 0.0, {5});
	Read();
	const int32 Before = Shown;
	Host.RefreshLast(1, 0, 30);
	Host.RefreshLast(2, 0, 30);
	Host.Refresh(3, 0, {1, 2});
	TestTrue(TEXT("The seconds that are left change, and the values of variables do not"),
	         Host.GetAll()[0].Numbers == TArray<int32>({7, 30}));
	TestTrue(TEXT("What passes keeps its numbers"), Host.GetAll().Num() == 2 && Host.GetAll()[1].Numbers == TArray<int32>({5}));
	Host.Refresh(1, 0, {});
	Host.RefreshLast(1, 0, 10);
	TestTrue(TEXT("Nothing is left of a mark"), Host.GetAll()[0].Numbers.IsEmpty());
	Read();
	TestEqual(TEXT("Nobody shows it a second time"), Shown, Before);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderActionEditTest, "RTS.WorldBuilder.ActionEdit",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderActionEditTest::RunTest(const FString&)
{
	using namespace WorldBuilderActionTestsPrivate;
	const TSharedRef<FWorldBuilderDocument> Document =
		FWorldBuilderDocument::MakeNew(TEXT("Unit test"), TEXT("Test"), WorldBuilderLimits::SmallMapComponents);
	const UWorldBuilderCatalog& Catalog = *NewObject<UWorldBuilderCatalog>(GetTransientPackage());
	Document->Header.Type = EWorldBuilderMapType::Mission;
	Document->Mission = MakeActionMission();
	FWorldBuilderHistory History;
	FWorldBuilderMissionEditor Editor;
	Editor.Begin(*Document, Catalog, [&History](FWorldBuilderEdit&& Edit) { History.Add(MoveTemp(Edit)); });
	FWorldBuilderTriggerEditor& Commands = Editor.GetTriggers();
	Commands.AddTrigger();
	int32 Lines = 0;
	for (const FWorldBuilderStatementInfo& Info : WorldBuilderStatements::GetAll())
	{
		if (Info.Kind < First || Info.Kind > Last)
		{
			continue;
		}
		const FString Name = Info.Name.ToString();
		++Lines;
		TestTrue(Name + TEXT(" can be added"), Commands.AddStatement(Info.Kind) && Commands.GetStatement()->Kind == Info.Kind);
		TestFalse(Name + TEXT(" is found by other words"), WorldBuilderStatements::GetSearchWords(Info.Kind).IsEmpty());
		// The catalog of this test has no units, and the player has to write the words.
		FWorldBuilderStatement Added = *Commands.GetStatement();
		WorldBuilderStatements::ForEachKey(Added, [this, &Name](EField, const int32& Key)
		{
			TestTrue(Name + TEXT(" starts with something of the map"), Key != INDEX_NONE);
		});
	}
	TestEqual(TEXT("All of them"), Lines, static_cast<int32>(Last) - static_cast<int32>(First) + 1);
	const FWorldBuilderTrigger& Trigger = Document->Mission.Triggers[0];
	TestEqual(TEXT("Time goes to the objective that counts it"), FindAction(Trigger, EKind::AddObjectiveTime).Objective, 1);
	Editor.RemoveObjective(0);
	TestEqual(TEXT("It keeps its objective"), FindAction(Document->Mission.Triggers[0], EKind::AddObjectiveTime).Objective, 0);
	return true;
}

#endif
