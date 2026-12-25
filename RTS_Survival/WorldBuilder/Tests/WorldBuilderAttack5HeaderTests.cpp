// Copyright (C) Bas Blokzijl - All rights reserved.

// Attacks on what the lists and the lobby show of a map file from somebody else. They read only the head of the file, and the checksum
// does not cover the names in it.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"

namespace WorldBuilderAttack5HeaderPrivate
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	TSharedRef<FWorldBuilderDocument> MakeCoopMap(const FString& Name)
	{
		const TSharedRef<FWorldBuilderDocument> Map =
			FWorldBuilderDocument::MakeNew(Name, TEXT("Test"), WorldBuilderLimits::SmallMapComponents);
		Map->Header.Type = EWorldBuilderMapType::Coop;
		Map->Header.bIsPlayable = true;
		Map->Header.Starts.SetNum(WorldBuilderLimits::MinCoopStarts);
		const int32 Quads = WorldBuilderLimits::SmallMapComponents * WorldBuilderLimits::ComponentQuads;
		Map->Terrain.Initialise(FIntPoint(Quads, Quads), {FName(TEXT("Grass"))});
		return Map;
	}

	/** @return Whether the letter moves or turns the text around it, instead of being one. */
	bool GetIsInvisibleOrder(const TCHAR Letter)
	{
		const uint32 Code = static_cast<uint32>(Letter);
		constexpr uint32 FirstLetter = 0x20;
		const bool bIsControl = Code < FirstLetter || (Code >= 0x7F && Code < 0xA0);
		const bool bIsNewLine = Code == 0x2028 || Code == 0x2029;
		const bool bTurnsText = (Code >= 0x202A && Code <= 0x202E) || (Code >= 0x2066 && Code <= 0x2069);
		return bIsControl || bIsNewLine || bTurnsText;
	}

	/** @return The numbers of such letters in a text. */
	FString ListInvisible(const FString& Text)
	{
		FString Found;
		for (const TCHAR Letter : Text)
		{
			if (GetIsInvisibleOrder(Letter))
			{
				Found += FString::Printf(TEXT("U+%04X "), static_cast<uint32>(Letter));
			}
		}
		return Found.TrimEnd();
	}

	bool TryRead(const FWorldBuilderDocument& Map, FWorldBuilderMapHeader& OutListed, TSharedPtr<FWorldBuilderDocument>& OutOpened)
	{
		const TArray<uint8> File = Map.ToBytes();
		FText Error;
		OutOpened = FWorldBuilderDocument::FromBytes(File, Error);
		return FWorldBuilderDocument::ReadHeader(File, OutListed) && OutOpened.IsValid();
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack5NameOrdersTest, "RTS.WorldBuilder.Attack5.NamesOfForeignMapsAreOneLine",
	WorldBuilderAttack5HeaderPrivate::Flags)

/** A name with line breaks pushes the other maps off the list, and one that turns the text around makes the rest of its line unreadable. */
bool FWorldBuilderAttack5NameOrdersTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack5HeaderPrivate;
	const FString LineBreaks = TEXT("Valley\n\n\n\nThe host left the match.\t");
	const FString Turned = FString(TEXT("Valley ")) + static_cast<TCHAR>(0x202E) + TEXT("reyalp owt rof");
	const FString Emoji = FString(TEXT("Caf")) + static_cast<TCHAR>(0x00E9) + static_cast<TCHAR>(0xD83D) + static_cast<TCHAR>(0xDE00);
	for (const FString& Name : {LineBreaks, Turned, Emoji})
	{
		FWorldBuilderMapHeader Listed;
		TSharedPtr<FWorldBuilderDocument> Opened;
		if (not TestTrue(TEXT("The file opens"), TryRead(*MakeCoopMap(Name), Listed, Opened)))
		{
			return false;
		}
		const FString InList = ListInvisible(Listed.Name);
		const FString InMap = ListInvisible(Opened->Header.Name);
		TestTrue(FString::Printf(TEXT("The name in the list of maps has signs that are no letters: %s"), *InList), InList.IsEmpty());
		TestTrue(FString::Printf(TEXT("The name of the opened map has signs that are no letters: %s"), *InMap), InMap.IsEmpty());
		if (Name == Emoji)
		{
			TestTrue(FString::Printf(TEXT("An ordinary name stays as it is: %s"), *Listed.Name),
			         Listed.Name.Equals(Emoji, ESearchCase::CaseSensitive));
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack5NoNameTest, "RTS.WorldBuilder.Attack5.EveryMapHasAName",
	WorldBuilderAttack5HeaderPrivate::Flags)

/** The name field can be emptied, and then the lists and the lobby show an empty line. */
bool FWorldBuilderAttack5NoNameTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack5HeaderPrivate;
	for (const FString& Name : {FString(), FString(TEXT("    "))})
	{
		FWorldBuilderMapHeader Listed;
		TSharedPtr<FWorldBuilderDocument> Opened;
		if (not TestTrue(TEXT("The file opens"), TryRead(*MakeCoopMap(Name), Listed, Opened)))
		{
			return false;
		}
		TestFalse(FString::Printf(TEXT("A map that was saved with the name \"%s\" has nothing to click on in the lobby: its name there is \"%s\""),
		                          *Name, *Listed.Name), Listed.Name.TrimStartAndEnd().IsEmpty());
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack5ListedStartsTest, "RTS.WorldBuilder.Attack5.LobbyAndMatchHaveTheSameStarts",
	WorldBuilderAttack5HeaderPrivate::Flags)

/** The lobby draws the starts of the head of the file on the picture; the match uses those of the opened map. */
bool FWorldBuilderAttack5ListedStartsTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack5HeaderPrivate;
	const TSharedRef<FWorldBuilderDocument> Map = MakeCoopMap(TEXT("Attack"));
	Map->Header.Starts[0].Position = FVector2D(10000.0, -5000.0);
	Map->Header.Starts[1].Position = FVector2D(60000.0, 0.0);
	Map->Header.Starts[2].Position = FVector2D(0.0, -24000.0);
	FWorldBuilderMapHeader Listed;
	TSharedPtr<FWorldBuilderDocument> Opened;
	if (not TestTrue(TEXT("The file opens"), TryRead(*Map, Listed, Opened))
		|| not TestEqual(TEXT("Starts in the list"), Listed.Starts.Num(), Opened->Header.Starts.Num()))
	{
		return false;
	}
	for (int32 Start = 0; Start < Listed.Starts.Num(); ++Start)
	{
		const FVector2D& Shown = Listed.Starts[Start].Position;
		const FVector2D& Used = Opened->Header.Starts[Start].Position;
		TestTrue(FString::Printf(TEXT("Start %d is at %s in the lobby and at %s in the match; the map reaches %.0f cm from its middle"), Start + 1,
		                         *Shown.ToString(), *Used.ToString(), Listed.GetHalfExtentCm()), Shown.Equals(Used, 1.0));
	}
	return true;
}

#endif
