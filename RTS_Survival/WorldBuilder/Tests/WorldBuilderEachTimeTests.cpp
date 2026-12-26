// Copyright (C) Bas Blokzijl - All rights reserved.

// Events that happen once for every single unit, and those about what the players do.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "RTS_Survival/TechTree/Technologies/Technologies.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderStatementTable.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderEventValues.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderStatementTexts.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderTriggerRunner.h"
#include "WorldBuilderBranchTestParts.h"

namespace WorldBuilderEachTimeTestsPrivate
{
	using namespace WorldBuilderTriggerTestParts;
	using namespace WorldBuilderBranchTestParts;
	using ESide = EWorldBuilderTriggerSide;
	using EType = EWorldBuilderSearchType;

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr int32 Seed = 1945;
	constexpr int32 CountId = 1;
	constexpr float LookSeconds = 1.f;
	constexpr EKind EachTime[] = {EKind::AnyLost, EKind::AnyAttacked, EKind::AnyEnters, EKind::AnyLeaves, EKind::BuildingBuilt,
		EKind::UnitTrained, EKind::TechResearched, EKind::Scavenged, EKind::StrikeCalled};

	/** A match in which the test decides how often something happens. */
	class FEachWorld final : public IWorldBuilderTriggerWorld
	{
	public:
		int32 Times = 0;
		bool bFits = true;
		int32 Noted = 0;
		int32 Forgotten = 0;

		virtual int32 CountUnitsIn(int32, ESide) const override { return 0; }
		virtual int32 CountArrivals(int32) const override { return 0; }
		virtual int32 CountLiving(int32) const override { return 0; }
		virtual int32 GetObjectiveLeft(int32) const override { return 1; }
		virtual int32 GetResource(EWorldBuilderTriggerResource, ESide) const override { return 0; }
		virtual ERTSGameDifficulty GetDifficulty() const override { return ERTSGameDifficulty::Normal; }
		virtual bool GetIsBaseAttacked(uint8) const override { return false; }
		virtual void Report(const FString&) override {}
		virtual int32 Execute(int32, int32, const FWorldBuilderStatement&) override { return INDEX_NONE; }
		virtual bool GetDoesFit(const int32 Units, const FWorldBuilderPlace&) const override { return Units < INDEX_NONE && bFits; }
		virtual void ForgetCause(int32) override { ++Forgotten; }

		virtual TArray<int32> ListHappened(const FWorldBuilderStatement&, const bool bNotes) override
		{
			constexpr int32 FirstNumber = -100;
			TArray<int32> Numbers;
			for (int32 Index = 0; Index < Times; ++Index)
			{
				Numbers.Add(bNotes ? FirstNumber - Noted++ : INDEX_NONE);
			}
			return Numbers;
		}
	};

	FWorldBuilderTrigger MakeCounter(const EKind Event, const int32 MaxRuns)
	{
		constexpr int32 SomeRegion = 5;
		FWorldBuilderStatement Line = WorldBuilderStatements::Make(Event);
		Line.PointKey = SomeRegion;
		FWorldBuilderTrigger Trigger = MakeTrigger(1, {Line}, {MakeVariableLine(EKind::ChangeVariable, CountId, 1)});
		Trigger.MaxRuns = MaxRuns;
		return Trigger;
	}

	TArray<FWorldBuilderVariable> MakeCount()
	{
		FWorldBuilderVariable Count;
		Count.Id = CountId;
		return {Count};
	}

	int32 ReadEachVersion(const FWorldBuilderDocument& Document)
	{
		const TArray<uint8> File = Document.ToBytes();
		int32 Version = 0;
		FMemory::Memcpy(&Version, &File[sizeof(uint32)], sizeof(Version));
		return Version;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderEachTimeRunTest, "RTS.WorldBuilder.EachTimeRuns", WorldBuilderEachTimeTestsPrivate::Flags)

bool FWorldBuilderEachTimeRunTest::RunTest(const FString&)
{
	using namespace WorldBuilderEachTimeTestsPrivate;
	constexpr int32 NoMost = WorldBuilderTriggerLimits::NoMaxRuns;
	constexpr int32 AtOnce = 3;
	for (const EKind Kind : EachTime)
	{
		FEachWorld World;
		FWorldBuilderTriggerRunner Runner({MakeCounter(Kind, NoMost)}, World, Seed, MakeCount());
		Runner.Advance(LookSeconds);
		TestEqual(TEXT("Nothing has happened"), Runner.GetRuns(0), 0);
		World.Times = AtOnce;
		Runner.Advance(LookSeconds);
		World.Times = 0;
		Runner.Advance(LookSeconds);
		// Hits come all the time, and wait for the pause of the trigger.
		const int32 Wanted = Kind == EKind::AnyAttacked ? 1 : AtOnce;
		TestEqual(FString::Printf(TEXT("Each one counts, kind %d"), static_cast<int32>(Kind)), Runner.GetVariable(CountId), Wanted);
	}
	constexpr int32 Most = 2;
	FEachWorld Busy;
	Busy.Times = AtOnce;
	FWorldBuilderTriggerRunner Limited({MakeCounter(EKind::AnyLost, Most)}, Busy, Seed, MakeCount());
	Limited.Advance(LookSeconds);
	Limited.Advance(LookSeconds);
	TestEqual(TEXT("Not more often than it may"), Limited.GetRuns(0), Most);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderEachTimeWaitTest, "RTS.WorldBuilder.EachTimeWaits", WorldBuilderEachTimeTestsPrivate::Flags)

bool FWorldBuilderEachTimeWaitTest::RunTest(const FString&)
{
	using namespace WorldBuilderEachTimeTestsPrivate;
	constexpr int32 NoMost = WorldBuilderTriggerLimits::NoMaxRuns;
	constexpr float WaitSeconds = 3.f;
	constexpr int32 AtOnce = 3;
	constexpr int32 ManyLooks = 20;
	const auto CountWithWait = [&](const EKind Kind)
	{
		FWorldBuilderTrigger Trigger = MakeCounter(Kind, NoMost);
		Trigger.PauseSeconds = WorldBuilderTriggerLimits::MinPauseSeconds;
		Trigger.Actions.Add(MakeWait(WaitSeconds));
		FEachWorld World;
		World.Times = AtOnce;
		FWorldBuilderTriggerRunner Runner({Trigger}, World, Seed, MakeCount());
		Runner.Advance(LookSeconds);
		TestEqual(TEXT("The first one runs, the others wait"), Runner.GetRuns(0), 1);
		World.Times = 0;
		for (int32 Look = 0; Look < ManyLooks; ++Look)
		{
			Runner.Advance(LookSeconds);
		}
		return Runner.GetVariable(CountId);
	};
	TestEqual(TEXT("None of the lost units is forgotten"), CountWithWait(EKind::AnyLost), AtOnce);
	TestEqual(TEXT("Hits do not wait"), CountWithWait(EKind::AnyAttacked), 1);

	// A trigger that waits very long remembers a limited number.
	constexpr int32 Flood = 5000;
	FWorldBuilderTrigger Slow = MakeCounter(EKind::AnyLost, NoMost);
	FWorldBuilderStatement Fits = WorldBuilderStatements::Make(EKind::UnitFits);
	Fits.TargetKey = WorldBuilderFields::Cause;
	Slow.Conditions = {Fits};
	Slow.Actions.Add(MakeWait(WaitSeconds));
	FEachWorld World;
	World.Times = Flood;
	FWorldBuilderTriggerRunner Runner({Slow}, World, Seed, MakeCount());
	Runner.Advance(LookSeconds);
	TestTrue(TEXT("The match knows what each was about"), World.Noted == Flood);
	TestTrue(TEXT("And forgets the rest"), World.Forgotten > Flood / 2);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderUnitFitsTest, "RTS.WorldBuilder.UnitFits", WorldBuilderEachTimeTestsPrivate::Flags)

bool FWorldBuilderUnitFitsTest::RunTest(const FString&)
{
	using namespace WorldBuilderEachTimeTestsPrivate;
	const auto CountRuns = [](const EKind Event, const bool bFits, const bool bIsNegated)
	{
		FWorldBuilderTrigger Trigger = MakeCounter(Event, WorldBuilderTriggerLimits::NoMaxRuns);
		FWorldBuilderStatement Fits = WorldBuilderStatements::Make(EKind::UnitFits);
		Fits.TargetKey = WorldBuilderFields::Cause;
		Fits.bIsNegated = bIsNegated;
		Trigger.Conditions = {Fits};
		FEachWorld World;
		World.Times = 1;
		World.bFits = bFits;
		FWorldBuilderTriggerRunner Runner({Trigger}, World, Seed, MakeCount());
		Runner.Advance(LookSeconds);
		return Runner.GetRuns(0);
	};
	constexpr bool bIsNegated = true;
	TestEqual(TEXT("It fits"), CountRuns(EKind::AnyLost, true, not bIsNegated), 1);
	TestEqual(TEXT("It does not"), CountRuns(EKind::AnyLost, false, not bIsNegated), 0);
	TestEqual(TEXT("Which is what the trigger asks for"), CountRuns(EKind::AnyLost, false, bIsNegated), 1);
	TestEqual(TEXT("Nobody set it off"), CountRuns(EKind::MatchStarts, true, not bIsNegated), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderEachTimeFileTest, "RTS.WorldBuilder.EachTimeFile", WorldBuilderEachTimeTestsPrivate::Flags)

bool FWorldBuilderEachTimeFileTest::RunTest(const FString&)
{
	using namespace WorldBuilderEachTimeTestsPrivate;
	const TSharedRef<FWorldBuilderDocument> Document =
		FWorldBuilderDocument::MakeNew(TEXT("Unit test"), TEXT("Test"), WorldBuilderLimits::SmallMapComponents);
	Document->Header.Type = EWorldBuilderMapType::Mission;
	FWorldBuilderMission& Mission = Document->Mission;
	FWorldBuilderPoint& Region = Mission.Points.AddDefaulted_GetRef();
	Region.Key = Document->TakeKey();
	Region.Shape = EWorldBuilderRegionShape::Circle;
	const int32 RegionKey = Region.Key;
	const auto ReadVersion = [&](const EKind Kind)
	{
		FWorldBuilderStatement Event = WorldBuilderStatements::Make(Kind);
		const bool bHasRegion = WorldBuilderStatements::Get(Kind).FindField(EWorldBuilderField::Region) != nullptr;
		Event.PointKey = bHasRegion ? RegionKey : Event.PointKey;
		Event.Place.RegionKey = WorldBuilderStatements::Get(Kind).FindField(EWorldBuilderField::SearchRegion) ? RegionKey : INDEX_NONE;
		Event.Place.Type = WorldBuilderStatements::GetIsAboutOne(Kind) ? EType::Tanks : EType::Any;
		Event.Stage = Kind == EKind::UnitTrained ? EWorldBuilderStage::Cancelled : EWorldBuilderStage::Finished;
		Event.BuiltKind = Kind == EKind::BuildingBuilt ? EWorldBuilderBuiltKind::Expansion : EWorldBuilderBuiltKind::Any;
		Event.Technology = Kind == EKind::TechResearched ? ETechnology::Tech_AutoLoader : ETechnology::Tech_NONE;
		Event.CalledStrike = Kind == EKind::StrikeCalled ? 2 : 0;
		Mission.Triggers = {MakeTrigger(1, {Event}, {MakeStatement(EKind::WinMatch)})};
		FText Error;
		const TSharedPtr<FWorldBuilderDocument> Loaded = FWorldBuilderDocument::FromBytes(Document->ToBytes(), Error);
		const bool bIsSame = Loaded.IsValid() && Loaded->Mission.Triggers == Mission.Triggers;
		TestTrue(FString::Printf(TEXT("The event is read again, kind %d %s"), static_cast<int32>(Kind), *Error.ToString()), bIsSame);
		return ReadEachVersion(*Document);
	};
	const int32 Before = ReadVersion(EKind::UnitsEnter);
	for (const EKind Kind : EachTime)
	{
		TestTrue(TEXT("Older games do not know it"), ReadVersion(Kind) > Before);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderEachTimeTextTest, "RTS.WorldBuilder.EachTimeTexts", WorldBuilderEachTimeTestsPrivate::Flags)

bool FWorldBuilderEachTimeTextTest::RunTest(const FString&)
{
	using namespace WorldBuilderEachTimeTestsPrivate;
	const TSharedRef<FWorldBuilderDocument> Document =
		FWorldBuilderDocument::MakeNew(TEXT("Unit test"), TEXT("Test"), WorldBuilderLimits::SmallMapComponents);
	FWorldBuilderPoint& Region = Document->Mission.Points.AddDefaulted_GetRef();
	Region.Key = Document->TakeKey();
	Region.Name = TEXT("The bridge");
	Region.Shape = EWorldBuilderRegionShape::Circle;
	const int32 RegionKey = Region.Key;
	UWorldBuilderCatalog* const Catalog = NewObject<UWorldBuilderCatalog>();
	const auto TestLine = [&](const EKind Kind, const TCHAR* const Expected, const TFunctionRef<void(FWorldBuilderStatement&)> Change)
	{
		FWorldBuilderStatement Line = WorldBuilderStatements::Make(Kind);
		Line.PointKey = RegionKey;
		Change(Line);
		const FString Text = WorldBuilderStatementTexts::GetSentence(*Document, *Catalog, Line).ToString();
		TestTrue(FString::Printf(TEXT("%s: %s"), Expected, *Text), Text.Equals(Expected, ESearchCase::CaseSensitive));
	};
	for (int32 Kind = 0; Kind < static_cast<int32>(EKind::Count); ++Kind)
	{
		const FWorldBuilderStatement Line = WorldBuilderStatements::Make(static_cast<EKind>(Kind));
		for (const FWorldBuilderSentencePart& Part : WorldBuilderStatementTexts::GetParts(*Document, *Catalog, Line))
		{
			TestFalse(FString::Printf(TEXT("Kind %d has a part of its sentence without words"), Kind), Part.Text.IsEmpty());
		}
	}
	const auto Nothing = [](FWorldBuilderStatement&) {};
	const auto OfType = [](const EType Type) { return [Type](FWorldBuilderStatement& Line) { Line.Place.Type = Type; }; };
	TestLine(EKind::AnyLost, TEXT("A unit of the enemy is destroyed"), Nothing);
	TestLine(EKind::AnyLost, TEXT("A tank of the enemy is destroyed"), OfType(EType::Tanks));
	TestLine(EKind::AnyAttacked, TEXT("A building of the players is attacked"), OfType(EType::Buildings));
	TestLine(EKind::AnyEnters, TEXT("A vehicle of the players enters The bridge"), OfType(EType::Vehicles));
	TestLine(EKind::BuildingBuilt, TEXT("The construction of an expansion by the players is started"), [](FWorldBuilderStatement& Line)
	{
		Line.BuiltKind = EWorldBuilderBuiltKind::Expansion;
		Line.Stage = EWorldBuilderStage::Started;
	});
	TestLine(EKind::UnitTrained, TEXT("The training of a light tank by the players is finished"), OfType(EType::LightTanks));
	TestLine(EKind::TechResearched, TEXT("The research of anything by the players is finished"), Nothing);
	TestLine(EKind::Scavenged, TEXT("Scavenging by the players is finished"), Nothing);
	TestLine(EKind::StrikeCalled, TEXT("A call by the players for any strike"), Nothing);
	TestLine(EKind::UnitFits, TEXT("The unit that set this off is a heavy tank of either side"), [](FWorldBuilderStatement& Line)
	{
		Line.TargetKey = WorldBuilderFields::Cause;
		Line.Place.Type = EType::HeavyTanks;
	});
	return true;
}

#endif
