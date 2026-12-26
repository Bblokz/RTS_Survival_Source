// Copyright (C) Bas Blokzijl - All rights reserved.

// What events and actions give to the lines below them, and what those lines do without it, in a match without a level.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "RTS_Survival/WorldBuilder/Document/WorldBuilderStatementTable.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderObjectCounts.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderEventValues.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderOwnIds.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderVariableText.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderTriggerRunner.h"
#include "RTS_Survival/WorldBuilder/UI/WorldBuilderMapNames.h"
#include "WorldBuilderBranchTestParts.h"

namespace WorldBuilderEventValueTestsPrivate
{
	using namespace WorldBuilderTriggerTestParts;
	using namespace WorldBuilderBranchTestParts;
	using EField = EWorldBuilderField;

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr int32 RegionKey = 11;
	constexpr int32 PointKey = 12;
	constexpr int32 ForceKey = 13;
	constexpr int32 Seed = 1945;
	constexpr int32 MadeId = 4;
	constexpr int32 TextId = 1;
	constexpr int32 PointId = 2;
	constexpr int32 UnitId = 3;
	constexpr int32 SwitchId = 4;
	constexpr float MinuteSeconds = 60.f;

	struct FDone
	{
		EKind Kind = EKind::Count;
		int32 Target = INDEX_NONE;
		int32 Place = INDEX_NONE;
		TArray<FString> Words;
	};

	/** A match in which the test decides who attacks, and when units are ready. */
	class FValueWorld final : public IWorldBuilderTriggerWorld
	{
	public:
		static constexpr int32 AttackedUnit = -100;
		static constexpr int32 AttackingUnit = -200;
		static constexpr int32 FirstMade = -300;

		bool bIsAttacked = false;
		bool bKnowsAttacker = true;
		EWorldBuilderUnitsState Made = EWorldBuilderUnitsState::Ready;
		int32 MadeCount = 0;
		TArray<FDone> Done;
		TArray<FString> NextWords;

		virtual int32 CountUnitsIn(int32, EWorldBuilderTriggerSide) const override { return 0; }
		virtual int32 CountArrivals(int32) const override { return 1; }
		virtual int32 CountLiving(int32) const override { return 1; }
		virtual int32 GetObjectiveLeft(int32) const override { return 1; }
		virtual int32 GetResource(EWorldBuilderTriggerResource, EWorldBuilderTriggerSide) const override { return 0; }
		virtual ERTSGameDifficulty GetDifficulty() const override { return ERTSGameDifficulty::Normal; }
		virtual bool GetIsBaseAttacked(uint8) const override { return bIsAttacked; }
		virtual void Report(const FString&) override {}
		virtual int32 NoteCause(const FWorldBuilderStatement& Event, const int32 Known) override
		{
			return Event.Kind == EKind::BaseAttacked ? AttackedUnit : Known;
		}
		virtual int32 GetAttackerOf(int32) const override { return bKnowsAttacker ? AttackingUnit : INDEX_NONE; }
		virtual EWorldBuilderUnitsState GetStateOf(int32) const override { return Made; }
		virtual TOptional<FString> GetNameOf(const int32 Key) const override
		{
			return Key == AttackingUnit ? FString(TEXT("T-34")) : FString(TEXT("Barracks"));
		}
		virtual void SetWords(const TArray<FString>& Words) override { NextWords = Words; }
		virtual int32 Execute(int32, int32, const FWorldBuilderStatement& Statement) override
		{
			Done.Add({Statement.Kind, Statement.TargetKey, Statement.PointKey, NextWords});
			return WorldBuilderStatements::GetBringsUnits(Statement.Kind) ? FirstMade - MadeCount++ : INDEX_NONE;
		}
		TArray<EKind> ListKinds() const
		{
			TArray<EKind> Kinds;
			for (const FDone& Each : Done)
			{
				Kinds.Add(Each.Kind);
			}
			return Kinds;
		}
	};

	/** @return An action at a place that only the match knows. */
	FWorldBuilderStatement MakePing(const int32 Key, const int32 Else = INDEX_NONE)
	{
		FWorldBuilderStatement Ping = MakeStatement(EKind::PingPlace);
		Ping.SetKey(EField::Place, Key);
		Ping.ElsePlaceKey = Else;
		return Ping;
	}

	/** @return A trigger with an event that has a unit, and one that has nothing. */
	FWorldBuilderTrigger MakeTwoEvents(const FStatements& Actions)
	{
		FWorldBuilderStatement Later = MakeStatement(EKind::TimePassed);
		Later.Minutes = 1.f;
		return MakeTrigger(1, {MakeStatement(EKind::BaseAttacked), Later}, Actions);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderEventValueTest, "RTS.WorldBuilder.EventValues", WorldBuilderEventValueTestsPrivate::Flags)

bool FWorldBuilderEventValueTest::RunTest(const FString&)
{
	using namespace WorldBuilderEventValueTestsPrivate;
	using WorldBuilderFields::Attacker;
	using WorldBuilderFields::Cause;
	FWorldBuilderStatement Message = MakeMessage(TEXT("By "));
	Message.Text += WorldBuilderVariableTexts::MakeMark(WorldBuilderVariableTexts::GetIdOfEvent(Attacker));
	const FWorldBuilderStatement Win = MakeStatement(EKind::WinMatch);
	const FStatements Actions = {MakePing(Cause), MakePing(Attacker, PointKey), Message, Win};

	FValueWorld Attack;
	Attack.bIsAttacked = true;
	FWorldBuilderTriggerRunner Attacked({MakeTwoEvents(Actions)}, Attack, Seed);
	Attacked.Advance(1.f);
	if (TestEqual(TEXT("An attack gives every value"), Attack.Done.Num(), 4))
	{
		TestEqual(TEXT("The place of the attack"), Attack.Done[0].Place, FValueWorld::AttackedUnit);
		TestEqual(TEXT("The place of the attacker"), Attack.Done[1].Place, FValueWorld::AttackingUnit);
		TestTrue(TEXT("The name of the attacker"), Attack.Done[2].Words == TArray<FString>{TEXT("T-34")});
	}

	FValueWorld Quiet;
	FWorldBuilderTriggerRunner Timed({MakeTwoEvents(Actions)}, Quiet, Seed);
	Timed.Advance(1.f);
	TestTrue(TEXT("Nothing before the time"), Quiet.Done.IsEmpty());
	Timed.Advance(MinuteSeconds);
	TestTrue(TEXT("Only what misses a value is skipped"), Quiet.ListKinds() == TArray<EKind>{EKind::PingPlace, EKind::WinMatch});
	TestTrue(TEXT("The other place is used"), Quiet.Done.Num() > 0 && Quiet.Done[0].Place == PointKey);

	FValueWorld Unseen;
	Unseen.bIsAttacked = true;
	Unseen.bKnowsAttacker = false;
	FWorldBuilderStatement Named = Message;
	Named.ElseText = TEXT("somebody");
	FWorldBuilderTriggerRunner Hidden({MakeTwoEvents({MakePing(Attacker), Named})}, Unseen, Seed);
	Hidden.Advance(1.f);
	TestTrue(TEXT("An attacker that nobody has seen"), Unseen.ListKinds() == TArray<EKind>{EKind::ShowMessage});
	TestTrue(TEXT("The word for it"), Unseen.Done.Num() > 0 && Unseen.Done[0].Words == TArray<FString>{TEXT("somebody")});
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderEventWasTest, "RTS.WorldBuilder.EventWas", WorldBuilderEventValueTestsPrivate::Flags)

bool FWorldBuilderEventWasTest::RunTest(const FString&)
{
	using namespace WorldBuilderEventValueTestsPrivate;
	constexpr int32 AttackId = 1;
	FWorldBuilderStatement Was = MakeStatement(EKind::EventWas);
	Was.EventId = AttackId;
	FWorldBuilderTrigger Trigger = MakeTwoEvents(MakeBranch({Was}, {MakeStatement(EKind::WinMatch)}, {MakeStatement(EKind::LoseMatch)}));
	Trigger.Events[0].EventId = AttackId;
	FValueWorld Attack;
	Attack.bIsAttacked = true;
	FWorldBuilderTriggerRunner(TArray<FWorldBuilderTrigger>{Trigger}, Attack, Seed).Advance(1.f);
	TestTrue(TEXT("The attack"), Attack.ListKinds() == TArray<EKind>{EKind::WinMatch});
	FValueWorld Quiet;
	FWorldBuilderTriggerRunner(TArray<FWorldBuilderTrigger>{Trigger}, Quiet, Seed).Advance(MinuteSeconds);
	TestTrue(TEXT("The time"), Quiet.ListKinds() == TArray<EKind>{EKind::LoseMatch});
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderMadeUnitsTest, "RTS.WorldBuilder.MadeUnits", WorldBuilderEventValueTestsPrivate::Flags)

bool FWorldBuilderMadeUnitsTest::RunTest(const FString&)
{
	using namespace WorldBuilderEventValueTestsPrivate;
	FWorldBuilderStatement Create = MakeStatement(EKind::FlyInUnits, PointKey);
	Create.UnitId = TEXT("test_tank");
	Create.EventId = MadeId;
	const FWorldBuilderStatement Follow = MakePing(WorldBuilderFields::GetKeyOfMade(MadeId));
	const FWorldBuilderStatement Win = MakeStatement(EKind::WinMatch);
	const FWorldBuilderTrigger Trigger = MakeTrigger(1, {MakeStatement(EKind::MatchStarts)}, {Create, Follow, Win});
	TestTrue(TEXT("The test action is whole"), WorldBuilderStatements::GetIsComplete(Create));

	FValueWorld World;
	World.Made = EWorldBuilderUnitsState::Coming;
	FWorldBuilderTriggerRunner Runner({Trigger}, World, Seed);
	Runner.Advance(1.f);
	Runner.Advance(1.f);
	TestTrue(TEXT("Everything below waits until the units are there"), World.ListKinds() == TArray<EKind>{EKind::FlyInUnits});
	World.Made = EWorldBuilderUnitsState::Ready;
	Runner.Advance(1.f);
	TestTrue(TEXT("Then it goes on"), World.ListKinds() == TArray<EKind>{EKind::FlyInUnits, EKind::PingPlace, EKind::WinMatch});
	TestTrue(TEXT("With the new units"), World.Done.Num() > 1 && World.Done[1].Place == FValueWorld::FirstMade);

	FValueWorld Nobody;
	Nobody.Made = EWorldBuilderUnitsState::Nobody;
	FWorldBuilderTriggerRunner(TArray<FWorldBuilderTrigger>{Trigger}, Nobody, Seed).Advance(1.f);
	TestTrue(TEXT("Units that never come are skipped"), Nobody.ListKinds() == TArray<EKind>{EKind::FlyInUnits, EKind::WinMatch});

	FWorldBuilderTrigger Pasted = Trigger;
	TArray<FWorldBuilderStatement> Copies = {Create, Follow};
	constexpr bool bIsFromElsewhere = false;
	WorldBuilderOwnIds::Renew(Copies, Pasted, bIsFromElsewhere);
	TestTrue(TEXT("A copy has its own number, and its follower names that"), Copies[0].EventId != MadeId
	         && Copies[1].PointKey == WorldBuilderFields::GetKeyOfMade(Copies[0].EventId));
	Pasted.Actions.RemoveAt(0);
	WorldBuilderOwnIds::ForgetMissing(Pasted);
	TestEqual(TEXT("Without its action the value is empty"), Pasted.Actions[0].PointKey, static_cast<int32>(INDEX_NONE));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderMaxRunsTest, "RTS.WorldBuilder.MaxRuns", WorldBuilderEventValueTestsPrivate::Flags)

bool FWorldBuilderMaxRunsTest::RunTest(const FString&)
{
	using namespace WorldBuilderEventValueTestsPrivate;
	constexpr int32 Minutes = 12;
	FWorldBuilderStatement EachMinute = MakeStatement(EKind::EveryMinutes);
	EachMinute.Minutes = 1.f;
	const auto Play = [&EachMinute](const int32 MaxRuns)
	{
		FWorldBuilderTrigger Trigger = MakeTrigger(1, {EachMinute}, {MakeStatement(EKind::WinMatch)});
		Trigger.MaxRuns = MaxRuns;
		FValueWorld World;
		FWorldBuilderTriggerRunner Runner({Trigger}, World, Seed);
		int32 LastMinute = 0;
		for (int32 Minute = 1; Minute <= Minutes; ++Minute)
		{
			const int32 Before = Runner.GetRuns(0);
			Runner.Advance(MinuteSeconds);
			LastMinute = Runner.GetRuns(0) > Before ? Minute : LastMinute;
		}
		return FIntPoint(Runner.GetRuns(0), LastMinute);
	};
	TestEqual(TEXT("At most 5 times is the first 5 minutes"), Play(5), FIntPoint(5, 5));
	TestEqual(TEXT("Without a maximum it goes on"), Play(WorldBuilderTriggerLimits::NoMaxRuns), FIntPoint(Minutes, Minutes));
	TestEqual(TEXT("Once"), Play(1), FIntPoint(1, 1));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderVariableTypesTest, "RTS.WorldBuilder.VariableTypes", WorldBuilderEventValueTestsPrivate::Flags)

bool FWorldBuilderVariableTypesTest::RunTest(const FString&)
{
	using namespace WorldBuilderEventValueTestsPrivate;
	using EType = EWorldBuilderVariableType;
	TArray<FWorldBuilderVariable> Variables;
	Variables.Add({TextId, TEXT("Name"), EType::Text});
	Variables.Add({PointId, TEXT("Goal"), EType::Point});
	Variables.Add({UnitId, TEXT("Hero"), EType::Unit, 0, FString(), ForceKey});
	Variables.Add({SwitchId, TEXT("Open"), EType::YesNo, 1});
	const auto MakeSet = [](const EKind Kind, const int32 Id)
	{
		FWorldBuilderStatement Set = MakeStatement(Kind);
		Set.VariableId = Id;
		return Set;
	};
	FWorldBuilderStatement SetText = MakeSet(EKind::SetTextVariable, TextId);
	SetText.Text = TEXT("Anna");
	FWorldBuilderStatement SetPoint = MakeSet(EKind::SetPointVariable, PointId);
	SetPoint.SetKey(EField::Place, PointKey);
	const FWorldBuilderStatement Ping = MakePing(WorldBuilderFields::GetKeyOfVariable(PointId));
	FWorldBuilderStatement Message = MakeMessage(TEXT("Hello "));
	Message.Text += WorldBuilderVariableTexts::MakeMark(TextId) + WorldBuilderVariableTexts::MakeMark(SwitchId);
	const FWorldBuilderTrigger Trigger = MakeTrigger(1, {MakeStatement(EKind::MatchStarts)},
	                                                 {Ping, SetText, SetPoint, Ping, Message, MakeSet(EKind::ForgetVariable, PointId), Ping});
	FValueWorld World;
	FWorldBuilderTriggerRunner Runner({Trigger}, World, Seed, Variables);
	Runner.Advance(1.f);
	// The world hears of the point too, so that the next action can be at the same place.
	TestTrue(TEXT("An empty point is skipped, before it is set and after it is forgotten"),
	         World.ListKinds() == TArray<EKind>{EKind::SetPointVariable, EKind::PingPlace, EKind::ShowMessage});
	TestTrue(TEXT("The point"), World.Done.Num() > 1 && World.Done[1].Place == PointKey);
	TestTrue(TEXT("The words"), World.Done.Num() > 2 && World.Done[2].Words == TArray<FString>{TEXT("Anna"), TEXT("yes")});
	TestEqual(TEXT("The unit of the start"), Runner.GetVariable(UnitId), ForceKey);

	const TSharedRef<FWorldBuilderDocument> Document =
		FWorldBuilderDocument::MakeNew(TEXT("Unit test"), TEXT("Test"), WorldBuilderLimits::SmallMapComponents);
	Document->Mission.Variables = Variables;
	Document->Mission.Variables[2].StartKey = INDEX_NONE;
	Document->Mission.Triggers = {Trigger};
	Document->Mission.Triggers[0].MaxRuns = 5;
	Document->Mission.Points.AddDefaulted_GetRef().Key = PointKey;
	FText Error;
	const TSharedPtr<FWorldBuilderDocument> Loaded = FWorldBuilderDocument::FromBytes(Document->ToBytes(), Error);
	if (TestTrue(TEXT("The map loads again"), Loaded.IsValid()))
	{
		TestTrue(TEXT("With the variables"), Loaded->Mission.Variables == Document->Mission.Variables);
		TestEqual(TEXT("With the maximum"), Loaded->Mission.Triggers[0].MaxRuns, 5);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderManyObjectsTest, "RTS.WorldBuilder.ManyObjects", WorldBuilderEventValueTestsPrivate::Flags)

bool FWorldBuilderManyObjectsTest::RunTest(const FString&)
{
	const UWorldBuilderCatalog* const Catalog = UWorldBuilderCatalog::Get();
	if (not TestNotNull(TEXT("The catalog"), Catalog))
	{
		return false;
	}
	const auto FindId = [Catalog](const EWorldBuilderPalette Palette)
	{
		const FWorldBuilderCatalogEntry* const Entry = Catalog->Entries.FindByPredicate(
			[Palette](const FWorldBuilderCatalogEntry& Each) { return Each.GetPalette() == Palette; });
		return Entry ? Entry->Id : NAME_None;
	};
	const FName ObjectId = FindId(EWorldBuilderPalette::Objects);
	const FName DoodadId = FindId(EWorldBuilderPalette::Doodads);
	FWorldBuilderObjectCounts Counts;
	Counts.Add(ObjectId, WorldBuilderLimits::MaxObjects);
	TestTrue(TEXT("Full of objects, with room for doodads"), Counts.GetFits() && Counts.GetRoomFor(ObjectId) == 0
	         && Counts.GetRoomFor(DoodadId) == WorldBuilderLimits::MaxDoodads);
	Counts.Add(DoodadId, WorldBuilderLimits::MaxDoodads + 1);
	TestTrue(TEXT("One doodad too many"), not Counts.GetFits() && Counts.GetRoomFor(DoodadId) == 0);

	const TSharedRef<FWorldBuilderDocument> Document =
		FWorldBuilderDocument::MakeNew(TEXT("Unit test"), TEXT("Test"), WorldBuilderLimits::SmallMapComponents);
	for (int32 Index = 0; Index < WorldBuilderLimits::MaxPlaced; ++Index)
	{
		FWorldBuilderObject Object;
		Object.CatalogId = Index < WorldBuilderLimits::MaxObjects ? ObjectId : DoodadId;
		Object.Position = FVector2D(Index % 100, Index / 100);
		Document->AddObject(Object);
	}
	FText Error;
	const TSharedPtr<FWorldBuilderDocument> Loaded = FWorldBuilderDocument::FromBytes(Document->ToBytes(), Error);
	if (TestTrue(TEXT("A full map loads again"), Loaded.IsValid()))
	{
		const FWorldBuilderObjectCounts Found = WorldBuilderObjectCounts::Count(Loaded->Objects);
		TestTrue(TEXT("With everything on it"), Found.Objects == WorldBuilderLimits::MaxObjects && Found.Doodads == WorldBuilderLimits::MaxDoodads);
	}

	FWorldBuilderMission Mission;
	for (int32 Id = 1; Id <= 5; ++Id)
	{
		Mission.Triggers.Add(WorldBuilderTriggerTestParts::MakeTrigger(Id, {}, {}));
	}
	TestEqual(TEXT("Three triggers below a region"), UWorldBuilderMapNames::ListTriggerLines(Mission, {1, 2, 3}).Num(), 3);
	const TArray<FText> Many = UWorldBuilderMapNames::ListTriggerLines(Mission, {1, 2, 3, 4, 5});
	TestTrue(TEXT("Of more, the first two and how many more"), Many.Num() == 3 && Many[2].ToString().Contains(TEXT("3")));
	return true;
}

#endif
