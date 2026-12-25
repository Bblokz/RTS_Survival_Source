// Copyright (C) Bas Blokzijl - All rights reserved.

// Attack round 1, by itself because it needs a few hundred MB for a moment: the largest map that the limits allow.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "WorldBuilderTriggerTestParts.h"

namespace WorldBuilderAttack1HeavyPrivate
{
	/** @return A map with full triggers: 60 messages each, of the longest length, in signs that take three bytes in a file. */
	TSharedRef<FWorldBuilderDocument> MakeMapWithWords(const int32 TriggerCount)
	{
		using namespace WorldBuilderTriggerTestParts;
		constexpr TCHAR ThreeByteSign = static_cast<TCHAR>(0x4E2D);
		const TSharedRef<FWorldBuilderDocument> Map =
			FWorldBuilderDocument::MakeNew(TEXT("Attack"), TEXT("Test"), WorldBuilderLimits::SmallMapComponents);
		Map->Header.Type = EWorldBuilderMapType::Mission;
		const FString Words = FString::ChrN(WorldBuilderTriggerLimits::MaxMessageLength, ThreeByteSign);
		TArray<FWorldBuilderStatement> Messages;
		Messages.Init(MakeMessage(*Words), WorldBuilderTriggerLimits::MaxActions);
		for (int32 Id = 1; Id <= TriggerCount; ++Id)
		{
			Map->Mission.Triggers.Add(MakeTrigger(Id, {}, Messages));
		}
		return Map;
	}
}

/** @brief A map within every limit must open again after saving; if it cannot, saving must say so and give no file. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack1LargestTest, "RTS.WorldBuilder.Attack1.LargestTextsOpenAgain",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderAttack1LargestTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack1HeavyPrivate;
	constexpr int32 Few = 10;
	// Of the 2048 that a map can have; together about 35 MB of text.
	constexpr int32 Many = 800;
	for (const int32 Count : {Few, Many})
	{
		const TSharedRef<FWorldBuilderDocument> Map = MakeMapWithWords(Count);
		const TArray<uint8> File = Map->ToBytes();
		if (File.IsEmpty())
		{
			// Saving then fails, and the earlier file and the open map stay.
			TestEqual(TEXT("Only a map that is too large may be refused when saving"), Count, Many);
			continue;
		}
		FText Error;
		const TSharedPtr<FWorldBuilderDocument> Loaded = FWorldBuilderDocument::FromBytes(File, Error);
		const FString Complaint = FString::Printf(TEXT("A map with %d of the %d allowed triggers was saved without a complaint, so it must open ")
			TEXT("again; the game says: %s"), Count, WorldBuilderTriggerLimits::MaxTriggers, *Error.ToString());
		if (TestTrue(Complaint, Loaded.IsValid()))
		{
			TestTrue(TEXT("Every trigger comes back"), Loaded->Mission.Triggers == Map->Mission.Triggers);
		}
	}
	return true;
}

#endif
