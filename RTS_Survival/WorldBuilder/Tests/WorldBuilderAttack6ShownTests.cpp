// Copyright (C) Bas Blokzijl - All rights reserved.

// Attack round 6: the list with which the host tells both PCs what the triggers show, late in a mission with a lot of story.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "RTS_Survival/WorldBuilder/Document/WorldBuilderVariable.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderShownActions.h"

namespace WorldBuilderAttack6ShownPrivate
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr bool bIsHostList = true;
	constexpr int32 StoryTrigger = 0;
	constexpr int32 MessageTrigger = 1;
	constexpr double SecondsBetween = 20.0;

	TArray<FString> MakeWords(const int32 Count)
	{
		TArray<FString> Words;
		Words.Init(FString::ChrN(WorldBuilderVariableLimits::MaxTextLength, TEXT('W')), Count);
		return Words;
	}

	/** @return The number of messages of the trigger that a player sees who reads the list after each of them. */
	int32 CountSeen(FWorldBuilderShownActions& Host, const int32 Messages, const double FirstSeconds)
	{
		constexpr bool bStays = false;
		constexpr int32 NamesInMessage = 3;
		FWorldBuilderShownReader Reader;
		int32 Seen = 0;
		const auto Count = [&Seen](const FWorldBuilderShownAction& Shown, const bool bIsOld)
		{
			Seen += Shown.Trigger == MessageTrigger && not bIsOld ? 1 : 0;
		};
		// The player has been there all the time.
		Reader.Read(Host.GetAll(), bIsHostList, Count);
		for (int32 Message = 0; Message < Messages; ++Message)
		{
			Host.Add(MessageTrigger, Message, bStays, FirstSeconds + Message * SecondsBetween, {}, MakeWords(NamesInMessage));
			Reader.Read(Host.GetAll(), bIsHostList, Count);
		}
		return Seen;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack6LongStoryTest, "RTS.WorldBuilder.Attack6.MessagesAfterALongStory",
	WorldBuilderAttack6ShownPrivate::Flags)

/**
 * Many lines have set the text of an objective, one after the other, each with two texts of variables in it. All those stay in the list,
 * although only the last one is on the screen. A message after that still has to reach the players.
 */
bool FWorldBuilderAttack6LongStoryTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack6ShownPrivate;
	constexpr int32 Messages = 5;
	constexpr int32 NamesInLine = 2;
	constexpr bool bStays = true;
	for (const int32 Lines : {20, 100, 300})
	{
		FWorldBuilderShownActions Host;
		double Seconds = 0.0;
		for (int32 Line = 0; Line < Lines; ++Line)
		{
			Host.Add(StoryTrigger, Line, bStays, Seconds, {}, MakeWords(NamesInLine));
			Seconds += SecondsBetween;
		}
		const int32 Kept = Host.GetAll().Num();
		const bool bHasNewest = Kept > 0 && Host.GetAll().Last().Action == Lines - 1;
		TestTrue(FString::Printf(TEXT("After %d new texts of an objective the newest one is in the list (%d entries)"), Lines, Kept), bHasNewest);
		TestEqual(FString::Printf(TEXT("After %d new texts of an objective (%d entries in the list), of %d messages the players see"), Lines, Kept,
		                          Messages), CountSeen(Host, Messages, Seconds), Messages);
	}
	return true;
}

#endif
