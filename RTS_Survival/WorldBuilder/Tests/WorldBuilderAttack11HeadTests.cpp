// Copyright (C) Bas Blokzijl - All rights reserved.

// Attack round 11, the head of a map file: what stands before the packed map. The list of maps, the lobby and the match all believe
// it, so a file that broke on its way to a friend must not come through with a start, a name or a promise that nobody saved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"

namespace WorldBuilderAttack11HeadPrivate
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr int32 IntSize = static_cast<int32>(sizeof(int32));
	constexpr int32 BitsPerByte = 8;

	/** Some bytes of a file, and what they say. */
	struct FPart
	{
		FString Name;
		int32 At = 0;
		int32 Size = 0;
	};

	int32 GetBytes(const FString& Text)
	{
		return FTCHARToUTF8(*Text).Length();
	}

	/** Without a terrain: only the head matters here, and thousands of files are opened. */
	TSharedRef<FWorldBuilderDocument> MakeMap()
	{
		static const FName Landscape(TEXT("WBAttack11_Highlands"));
		const TSharedRef<FWorldBuilderDocument> Map =
			FWorldBuilderDocument::MakeNew(TEXT("WBAttack11_Bridge"), Landscape, WorldBuilderLimits::LargeMapComponents);
		Map->Header.Description = TEXT("Two bridges and a mill.");
		Map->Header.SavedAt = FDateTime(2026, 12, 24, 18, 30, 0);
		Map->Header.Starts = {{FVector2D(-20000.0, 15000.0), 90.f}, {FVector2D(20000.0, -15000.0), 270.f}};
		constexpr int32 PictureBytes = 24;
		for (int32 Index = 0; Index < PictureBytes; ++Index)
		{
			Map->Header.PreviewPng.Add(static_cast<uint8>(Index));
		}
		Map->Header.bIsPlayable = true;
		Map->Header.bIsFitForLan = true;
		return Map;
	}

	/** @return Where the head of a map file has its values, without the lengths of the texts and lists. */
	TArray<FPart> ListParts(const FWorldBuilderMapHeader& Header)
	{
		constexpr int32 MagicAndVersion = 2 * IntSize;
		TArray<FPart> Parts;
		int32 At = MagicAndVersion;
		const auto Add = [&Parts, &At](const TCHAR* const Name, const int32 Size)
		{
			Parts.Add({Name, At, Size});
			At += Size;
		};
		Add(TEXT("the id"), static_cast<int32>(sizeof(FGuid)));
		At += IntSize;
		Add(TEXT("the name"), GetBytes(Header.Name));
		At += IntSize;
		Add(TEXT("the description"), GetBytes(Header.Description));
		At += IntSize;
		Add(TEXT("the landscape"), GetBytes(Header.LandscapeId.ToString()));
		// The size of the map stands here; the ground behind it only fits one size, so a wrong one is noticed.
		At += IntSize;
		Add(TEXT("the time of saving"), static_cast<int32>(sizeof(int64)));
		At += IntSize;
		constexpr int32 NumbersPerStart = 3;
		Add(TEXT("the start positions"), Header.Starts.Num() * NumbersPerStart * IntSize);
		At += IntSize;
		Add(TEXT("the picture"), Header.PreviewPng.Num());
		return Parts;
	}

	/** @return How far the most moved start is from where it was saved, in cm; a turn of one degree counts as one metre. */
	double GetFarthest(const FWorldBuilderMapHeader& Saved, const FWorldBuilderMapHeader& Opened)
	{
		constexpr double CmPerDegree = 100.0;
		double Farthest = 0.0;
		for (int32 Index = 0; Index < FMath::Min(Saved.Starts.Num(), Opened.Starts.Num()); ++Index)
		{
			const double Turn = FMath::Abs(FMath::FindDeltaAngleDegrees(Saved.Starts[Index].Yaw, Opened.Starts[Index].Yaw));
			const double Way = FVector2D::Distance(Saved.Starts[Index].Position, Opened.Starts[Index].Position);
			Farthest = FMath::Max3(Farthest, Way, Turn * CmPerDegree);
		}
		return Farthest;
	}

	bool GetIsSameInList(const FWorldBuilderMapHeader& Saved, const FWorldBuilderMapHeader& Opened)
	{
		return Saved.Id == Opened.Id && Saved.Name.Equals(Opened.Name, ESearchCase::CaseSensitive)
			&& Saved.Description.Equals(Opened.Description, ESearchCase::CaseSensitive) && Saved.LandscapeId == Opened.LandscapeId
			&& Saved.SavedAt == Opened.SavedAt && Saved.PreviewPng == Opened.PreviewPng;
	}

	/** Opens the file once for each bit of a part, with that bit turned over. */
	void ForEachWrongBit(const TArray<uint8>& File, const FPart& Part, const TFunctionRef<void(const FWorldBuilderMapHeader&)> Opened)
	{
		for (int32 Bit = 0; Bit < Part.Size * BitsPerByte; ++Bit)
		{
			TArray<uint8> Changed = File;
			Changed[Part.At + Bit / BitsPerByte] ^= static_cast<uint8>(1u << (Bit % BitsPerByte));
			FText Error;
			const TSharedPtr<FWorldBuilderDocument> Map = FWorldBuilderDocument::FromBytes(Changed, Error);
			if (Map.IsValid())
			{
				Opened(Map->Header);
			}
		}
	}
}

/**
 * A friend sends a map and one bit of the file turns over: a bad USB stick or a broken download. The map has a checksum for that,
 * but nothing looks at the start positions. The file opens without a word, and a headquarters stands on another part of the map,
 * such as in a lake or beside the enemy.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack11StartsTest, "RTS.WorldBuilder.Attack11.WrongBitMovesNoStart",
	WorldBuilderAttack11HeadPrivate::Flags)

bool FWorldBuilderAttack11StartsTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack11HeadPrivate;
	const TSharedRef<FWorldBuilderDocument> Map = MakeMap();
	const TArray<uint8> File = Map->ToBytes();
	constexpr double CmPerMetre = 100.0;
	constexpr double Allowed = CmPerMetre;
	int32 Moved = 0;
	double Farthest = 0.0;
	for (const FPart& Part : ListParts(Map->Header))
	{
		if (Part.Name != TEXT("the start positions"))
		{
			continue;
		}
		ForEachWrongBit(File, Part, [&](const FWorldBuilderMapHeader& Opened)
		{
			const double Way = GetFarthest(Map->Header, Opened);
			Moved += Way > Allowed ? 1 : 0;
			Farthest = FMath::Max(Farthest, Way);
		});
	}
	TestEqual(FString::Printf(TEXT("Files with one wrong bit that open with a start more than 1 m or 1 degree off; the farthest is %.0f m off"),
	                          Farthest / CmPerMetre), Moved, 0);
	return true;
}

/**
 * The same with what the list of maps shows. With a wrong bit in the id the map is another map: saving makes a second file, and in
 * co-op "you do not have this map". With one in the landscape the ground is unknown and the map cannot be built on or played.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack11ListTest, "RTS.WorldBuilder.Attack11.WrongBitChangesNoNameOrLandscape",
	WorldBuilderAttack11HeadPrivate::Flags)

bool FWorldBuilderAttack11ListTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack11HeadPrivate;
	const TSharedRef<FWorldBuilderDocument> Map = MakeMap();
	const TArray<uint8> File = Map->ToBytes();
	FText Error;
	const TSharedPtr<FWorldBuilderDocument> Same = FWorldBuilderDocument::FromBytes(File, Error);
	if (not TestTrue(TEXT("The unchanged file opens as it was saved"), Same.IsValid() && GetIsSameInList(Map->Header, Same->Header)))
	{
		return false;
	}
	for (const FPart& Part : ListParts(Map->Header))
	{
		int32 Different = 0;
		ForEachWrongBit(File, Part, [&](const FWorldBuilderMapHeader& Opened)
		{
			Different += GetIsSameInList(Map->Header, Opened) ? 0 : 1;
		});
		TestEqual(FString::Printf(TEXT("Files that open with one wrong bit in %s, of %d"), *Part.Name, Part.Size * BitsPerByte), Different, 0);
	}
	return true;
}

/**
 * The PC goes off or the stick is pulled out while a map is copied, so the end of the file is missing, however little. The lobbies ask
 * GetIsWhole before they offer a map. If that were wrong for one length, everybody would load the level of a map that never comes.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack11CutTest, "RTS.WorldBuilder.Attack11.CutFileIsNeverWhole",
	WorldBuilderAttack11HeadPrivate::Flags)

bool FWorldBuilderAttack11CutTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack11HeadPrivate;
	const TArray<uint8> File = MakeMap()->ToBytes();
	TestTrue(TEXT("The complete file is whole"), FWorldBuilderDocument::GetIsWhole(File));
	int32 Whole = 0;
	int32 Longest = 0;
	for (int32 Length = 0; Length < File.Num(); ++Length)
	{
		const bool bIsWhole = FWorldBuilderDocument::GetIsWhole(TArray<uint8>(File.GetData(), Length));
		Whole += bIsWhole ? 1 : 0;
		Longest = bIsWhole ? Length : Longest;
	}
	TestEqual(FString::Printf(TEXT("Cut files that count as whole; the longest has %d of %d bytes"), Longest, File.Num()), Whole, 0);
	return true;
}

#endif
