// Copyright (C) Bas Blokzijl - All rights reserved.

// Maps with as many triggers and variables as there can be.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderTriggerIndex.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderTriggerCheck.h"
#include "WorldBuilderTriggerTestParts.h"

namespace WorldBuilderLongListTestsPrivate
{
	using namespace WorldBuilderTriggerTestParts;
	using EKind = EWorldBuilderStatementKind;

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr int32 LongListVersion = 8;

	/** @return A map on which each trigger runs the one before it in the list; only the last one begins by itself. */
	TSharedRef<FWorldBuilderDocument> MakeChain(const int32 Triggers, const int32 Variables)
	{
		constexpr int32 ComponentsPerSide = WorldBuilderLimits::SmallMapComponents;
		constexpr int32 Quads = ComponentsPerSide * WorldBuilderLimits::ComponentQuads;
		const TSharedRef<FWorldBuilderDocument> Map = FWorldBuilderDocument::MakeNew(TEXT("Unit test"), TEXT("Test"), ComponentsPerSide);
		Map->Terrain.Initialise(FIntPoint(Quads, Quads), {TEXT("Grass")});
		Map->Header.Type = EWorldBuilderMapType::Mission;
		for (int32 Id = 1; Id <= Triggers; ++Id)
		{
			const EKind Event = Id == Triggers ? EKind::MatchStarts : EKind::TriggerRan;
			Map->Mission.Triggers.Add(MakeTrigger(Id, {MakeStatement(Event, Id + 1)}, {MakeMessage(TEXT("Test"))}));
		}
		for (int32 Id = 1; Id <= Variables; ++Id)
		{
			Map->Mission.Variables.Add({Id, FString::Printf(TEXT("Variable %d"), Id), EWorldBuilderVariableType::Number, Id});
		}
		return Map;
	}

	int32 ReadVersionOf(const TArray<uint8>& File)
	{
		// Behind the four letters of the kind of file.
		int32 Version = 0;
		FMemory::Memcpy(&Version, &File[sizeof(uint32)], sizeof(Version));
		return Version;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderLongListFileTest, "RTS.WorldBuilder.LongListFile", WorldBuilderLongListTestsPrivate::Flags)

bool FWorldBuilderLongListFileTest::RunTest(const FString&)
{
	using namespace WorldBuilderLongListTestsPrivate;
	constexpr int32 Before = WorldBuilderTriggerLimits::MaxTriggersBefore;
	TestTrue(TEXT("What older games can hold is still for them"), ReadVersionOf(MakeChain(Before, Before)->ToBytes()) < LongListVersion);
	TestEqual(TEXT("More triggers are not"), ReadVersionOf(MakeChain(Before + 1, 0)->ToBytes()), LongListVersion);
	TestEqual(TEXT("Nor more variables"), ReadVersionOf(MakeChain(0, Before + 1)->ToBytes()), LongListVersion);

	const TSharedRef<FWorldBuilderDocument> Full =
		MakeChain(WorldBuilderTriggerLimits::MaxTriggers, WorldBuilderVariableLimits::MaxVariables);
	FText Error;
	const TSharedPtr<FWorldBuilderDocument> Loaded = FWorldBuilderDocument::FromBytes(Full->ToBytes(), Error);
	TestTrue(TEXT("A full map comes back ") + Error.ToString(), Loaded.IsValid() && Loaded->Mission == Full->Mission);
	Full->Mission.Triggers.Add(MakeTrigger(WorldBuilderTriggerLimits::MaxTriggers + 1, {}, {}));
	TestFalse(TEXT("One trigger too many"), FWorldBuilderDocument::FromBytes(Full->ToBytes(), Error).IsValid());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderLongListCheckTest, "RTS.WorldBuilder.LongListCheck", WorldBuilderLongListTestsPrivate::Flags)

bool FWorldBuilderLongListCheckTest::RunTest(const FString&)
{
	using namespace WorldBuilderLongListTestsPrivate;
	constexpr int32 Count = WorldBuilderTriggerLimits::MaxTriggers;
	constexpr double MostSeconds = 1.0;
	const TSharedRef<FWorldBuilderDocument> Map = MakeChain(Count, 0);
	const FWorldBuilderTriggerIndex Index(Map->Mission);
	TestEqual(TEXT("The index finds a trigger"), Index.FindTrigger(Count), Count - 1);
	TestTrue(TEXT("And who waits for it"), Index.FindListeners(Count).Num() == 1 && Index.FindListeners(Count)[0] == Count - 1);

	const UWorldBuilderCatalog& Catalog = *NewObject<UWorldBuilderCatalog>(GetTransientPackage());
	const double Start = FPlatformTime::Seconds();
	const TArray<bool> Possible = WorldBuilderTriggers::ListPossible(Map->Mission);
	const int32 Problems = WorldBuilderTriggerCheck::Find(*Map, Catalog).Num();
	const double Seconds = FPlatformTime::Seconds() - Start;
	// Behind the triggers stand their parts for an objective, which these do not have.
	TestFalse(TEXT("Every trigger of the chain can run"), MakeArrayView(Possible).Left(Count).Contains(false));
	TestEqual(TEXT("The chain has no problems"), Problems, 0);
	AddInfo(FString::Printf(TEXT("The check of %d triggers took %.0f ms"), Count, Seconds * 1000.0));
	TestTrue(TEXT("The check is quick enough to run while the player works"), Seconds < MostSeconds);

	Map->Mission.Triggers.Last().Events.Reset();
	TestFalse(TEXT("Without its beginning none of them can"), WorldBuilderTriggers::ListPossible(Map->Mission).Contains(true));
	return true;
}

#endif
