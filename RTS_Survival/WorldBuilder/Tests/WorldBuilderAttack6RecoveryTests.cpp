// Copyright (C) Bas Blokzijl - All rights reserved.

// Attack round 6: the file of a friend beside the player's own one, after a crash. WRITES to Saved/CustomMaps and to its folder for
// recovered maps, as the other tests of maps do: only files of a map that it has just made, which it deletes again.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderMapLibrary.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderRecovery.h"

namespace WorldBuilderAttack6RecoveryPrivate
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	/** Deletes every file of one map when it goes out of sight, whatever name saving has given them. */
	struct FCleanUp
	{
		FGuid Id;
		TArray<FString> Paths;

		explicit FCleanUp(const FGuid& MapId)
			: Id(MapId)
		{
		}

		~FCleanUp()
		{
			for (const FWorldBuilderMapFile& File : WorldBuilderMapLibrary::ListFiles())
			{
				if (File.Header.Id == Id)
				{
					Paths.AddUnique(File.FilePath);
				}
			}
			for (const FString& Path : Paths)
			{
				(void)IFileManager::Get().Delete(*Path, false, true, true);
			}
		}

		FCleanUp(const FCleanUp&) = delete;
		FCleanUp& operator=(const FCleanUp&) = delete;
	};

	/** @return A map that can be saved, or null without a catalog. */
	TSharedPtr<FWorldBuilderDocument> MakeMap()
	{
		const UWorldBuilderCatalog* const Catalog = UWorldBuilderCatalog::Get();
		if (not IsValid(Catalog) || Catalog->Landscapes.IsEmpty())
		{
			return nullptr;
		}
		const TSharedRef<FWorldBuilderDocument> Map =
			FWorldBuilderDocument::MakeNew(TEXT("WBAttack6"), Catalog->Landscapes[0].Id, WorldBuilderLimits::SmallMapComponents);
		const int32 Quads = WorldBuilderLimits::SmallMapComponents * WorldBuilderLimits::ComponentQuads;
		Map->Terrain.Initialise(FIntPoint(Quads, Quads), {FName(TEXT("Grass"))});
		return Map;
	}

	/** @return The description of the map in a file, or what is wrong with the file. */
	FString Describe(const FString& Path)
	{
		TArray<uint8> Bytes;
		if (not FPaths::FileExists(Path) || not FFileHelper::LoadFileToArray(Bytes, *Path))
		{
			return TEXT("(no file)");
		}
		FWorldBuilderMapHeader Header;
		return FWorldBuilderDocument::ReadHeader(Bytes, Header) ? Header.Description : FString(TEXT("(damaged)"));
	}

	/** Writes a map as its owner has changed it. @param SecondsLater Than the last save of it. */
	bool WriteVersion(const FWorldBuilderDocument& Map, const TCHAR* const Description, const double SecondsLater, const FString& Path)
	{
		FWorldBuilderDocument Version = Map;
		Version.Header.Description = Description;
		Version.Header.SavedAt += FTimespan::FromSeconds(SecondsLater);
		return WorldBuilderMapLibrary::WriteFile(Path, Version.ToBytes());
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack6RecoveredTest, "RTS.WorldBuilder.Attack6.RecoveredMapKeepsTheFileOfAFriend",
	WorldBuilderAttack6RecoveryPrivate::Flags)

/**
 * The player has a map, and beside it the later version that a friend sent back. The game crashes while the player works on the own one.
 * The player restores that work and saves it. The file of the friend is no older file of this map: it has to stay as it is.
 */
bool FWorldBuilderAttack6RecoveredTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack6RecoveryPrivate;
	const TSharedPtr<FWorldBuilderDocument> Map = MakeMap();
	if (not TestTrue(TEXT("The catalog has a landscape for a new map"), Map.IsValid()))
	{
		return false;
	}
	FCleanUp Files(Map->Header.Id);
	const FString Id = Map->Header.Id.ToString(EGuidFormats::Digits);
	const FString OfFriend = WorldBuilderMapLibrary::GetFolder() / FString::Printf(TEXT("WBAttack6_from_friend_%s.rwbmap"), *Id);
	const FString Recovered = FWorldBuilderRecovery::GetDefaultFolder() / FString::Printf(TEXT("WBAttack6_%s.attack"), *Id);
	Files.Paths = {OfFriend, Recovered};
	FText Error;
	Map->Header.Description = TEXT("own, first");
	if (not TestTrue(TEXT("The own map is saved"), WorldBuilderMapLibrary::Save(*Map, Error)))
	{
		return false;
	}
	const FString OwnPath = Map->FilePath;
	Files.Paths.AddUnique(OwnPath);
	const bool bIsWritten = WriteVersion(*Map, TEXT("of the friend"), 2.0, OfFriend) && WriteVersion(*Map, TEXT("own, later"), 0.0, Recovered);
	const TSharedPtr<FWorldBuilderDocument> Restored = WorldBuilderMapLibrary::Load(Recovered, Error);
	if (not TestTrue(TEXT("The files are written, and the copy of the crashed game opens"), bIsWritten && Restored.IsValid()))
	{
		return false;
	}
	TestTrue(TEXT("The restored map is saved"), WorldBuilderMapLibrary::Save(*Restored, Error));
	Files.Paths.AddUnique(Restored->FilePath);
	TestEqual(TEXT("The file of the friend, after the player saved the restored map, holds the version"), *Describe(OfFriend),
	          TEXT("of the friend"));
	TestEqual(TEXT("The file to which the restored map was saved holds the version"), *Describe(Restored->FilePath), TEXT("own, later"));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack6RecoveredAloneTest, "RTS.WorldBuilder.Attack6.RecoveredMapReplacesTheOwnFile",
	WorldBuilderAttack6RecoveryPrivate::Flags)

/** The same without a friend: the restored map takes the place of the own file, also when it has got another name meanwhile. */
bool FWorldBuilderAttack6RecoveredAloneTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack6RecoveryPrivate;
	const TSharedPtr<FWorldBuilderDocument> Map = MakeMap();
	if (not TestTrue(TEXT("The catalog has a landscape for a new map"), Map.IsValid()))
	{
		return false;
	}
	FCleanUp Files(Map->Header.Id);
	const FString Id = Map->Header.Id.ToString(EGuidFormats::Digits);
	const FString Recovered = FWorldBuilderRecovery::GetDefaultFolder() / FString::Printf(TEXT("WBAttack6_%s.attack"), *Id);
	Files.Paths = {Recovered};
	FText Error;
	if (not TestTrue(TEXT("The own map is saved"), WorldBuilderMapLibrary::Save(*Map, Error)))
	{
		return false;
	}
	Files.Paths.AddUnique(Map->FilePath);
	FWorldBuilderDocument Renamed = *Map;
	Renamed.Header.Name = TEXT("WBAttack6 renamed");
	const bool bIsWritten = WriteVersion(Renamed, TEXT("own, later"), 0.0, Recovered);
	const TSharedPtr<FWorldBuilderDocument> Restored = WorldBuilderMapLibrary::Load(Recovered, Error);
	if (not TestTrue(TEXT("The copy of the crashed game is written and opens"), bIsWritten && Restored.IsValid()))
	{
		return false;
	}
	TestTrue(TEXT("The restored map is saved"), WorldBuilderMapLibrary::Save(*Restored, Error));
	Files.Paths.AddUnique(Restored->FilePath);
	const int32 Left = WorldBuilderMapLibrary::ListFiles().FilterByPredicate([&Map](const FWorldBuilderMapFile& File)
	{
		return File.Header.Id == Map->Header.Id;
	}).Num();
	TestEqual(TEXT("Files of the map after a restored map with a new name was saved"), Left, 1);
	TestEqual(TEXT("The file that is left holds the version"), *Describe(Restored->FilePath), TEXT("own, later"));
	return true;
}

#endif
