// Copyright (C) Bas Blokzijl - All rights reserved.

// Attacks on the folder with maps: players put files of others in it, also twice and with any name. WRITES to Saved/CustomMaps, as the
// other tests of maps do: only files of maps that it has just made, which it deletes again. It never writes a map of the player.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "HAL/FileManager.h"
#include "RTS_Survival/Game/Net/Lobby/RTSCoopCustomMap.h"
#include "RTS_Survival/Game/Net/Start/RTSStartWire.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Coop/WorldBuilderCoopMaps.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderMapLibrary.h"

namespace WorldBuilderAttack5FolderPrivate
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	/** The files of one new map; they go away with this. */
	struct FOwnFiles
	{
		FGuid Id;
		TArray<FString> Paths;

		explicit FOwnFiles(const FGuid& MapId)
			: Id(MapId)
		{
		}

		~FOwnFiles()
		{
			for (const FString& Path : Paths)
			{
				(void)IFileManager::Get().Delete(*Path, false, true, true);
			}
		}

		FOwnFiles(const FOwnFiles&) = delete;
		FOwnFiles& operator=(const FOwnFiles&) = delete;

		/** @return The path of a new file of the map, or nothing when it could not be written. */
		FString Write(const TCHAR* const Suffix, const TArray<uint8>& Bytes)
		{
			const FString Name = FString::Printf(TEXT("WBAttack5_%s_%s.rwbmap"), *Id.ToString(EGuidFormats::Digits), Suffix);
			const FString Path = WorldBuilderMapLibrary::GetFolder() / Name;
			Paths.Add(Path);
			return WorldBuilderMapLibrary::WriteFile(Path, Bytes) ? Path : FString();
		}
	};

	/** @return The landscape of the catalog with this number, if both PCs can have a level for it. */
	const FWorldBuilderLandscapeTheme* FindLandscape(const int32 Index)
	{
		const UWorldBuilderCatalog* const Catalog = UWorldBuilderCatalog::Get();
		return IsValid(Catalog) && Catalog->Landscapes.IsValidIndex(Index) ? &Catalog->Landscapes[Index] : nullptr;
	}

	int32 GetLevel(const FWorldBuilderLandscapeTheme& Landscape)
	{
		return FRTSCoopCustomMap::FindLevel(Landscape.TemplateMap.ToSoftObjectPath().GetLongPackageName());
	}

	TSharedRef<FWorldBuilderDocument> MakeCoopMap(const FName LandscapeId)
	{
		const TSharedRef<FWorldBuilderDocument> Map =
			FWorldBuilderDocument::MakeNew(TEXT("WBAttack5"), LandscapeId, WorldBuilderLimits::SmallMapComponents);
		Map->Header.Type = EWorldBuilderMapType::Coop;
		Map->Header.bIsPlayable = true;
		Map->Header.SavedAt = FDateTime::UtcNow();
		for (const double X : {-15000.0, 15000.0, 0.0})
		{
			Map->Header.Starts.AddDefaulted_GetRef().Position = FVector2D(X, X == 0.0 ? 18000.0 : 0.0);
		}
		const int32 Quads = WorldBuilderLimits::SmallMapComponents * WorldBuilderLimits::ComponentQuads;
		Map->Terrain.Initialise(FIntPoint(Quads, Quads), {FName(TEXT("Grass"))});
		return Map;
	}

	/** @return The choice of the host, as the lobby sends it to the other PC. */
	FRTSCoopCustomMap MakeChoice(const FWorldBuilderDocument& Map, const TArray<uint8>& Bytes, const int32 Level)
	{
		FRTSCoopCustomMap Choice;
		Choice.Id = Map.Header.Id;
		Choice.Level = static_cast<uint8>(Level);
		Choice.Digest = FRTSStartWire::Hash(Bytes);
		Choice.Name = Map.Header.Name;
		Choice.StartCount = static_cast<uint8>(Map.Header.Starts.Num());
		return Choice;
	}

	/** Makes a later version of the map, as somebody who has worked on it saves it. */
	void ChangeLater(FWorldBuilderDocument& Map)
	{
		constexpr double LaterSeconds = 2.0;
		Map.Header.Description += TEXT("Later. ");
		Map.Header.SavedAt += FTimespan::FromSeconds(LaterSeconds);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack5TwoVersionsTest, "RTS.WorldBuilder.Attack5.HostsFileBesideANewerOne",
	WorldBuilderAttack5FolderPrivate::Flags)

/**
 * The second player has a newer version of the map of the host. The lobby says "Copy the host's map file to Saved/CustomMaps and join again",
 * and the player does so. Now both files are there.
 */
bool FWorldBuilderAttack5TwoVersionsTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack5FolderPrivate;
	const FWorldBuilderLandscapeTheme* const Landscape = FindLandscape(0);
	if (not TestNotNull(TEXT("A landscape in the catalog"), Landscape))
	{
		return false;
	}
	const TSharedRef<FWorldBuilderDocument> Map = MakeCoopMap(Landscape->Id);
	const TArray<uint8> OfHost = Map->ToBytes();
	const FRTSCoopCustomMap ChoiceOfHost = MakeChoice(*Map, OfHost, GetLevel(*Landscape));
	TestTrue(TEXT("The lobby accepts the choice"), ChoiceOfHost.Legal());
	FOwnFiles Files(Map->Header.Id);
	const bool bIsWritten = not Files.Write(TEXT("host"), OfHost).IsEmpty();
	FText Error;
	const bool bIsFoundAlone = bIsWritten && WorldBuilderCoopMaps::Load(ChoiceOfHost, Error).IsValid();
	if (not TestTrue(TEXT("The file of the host is found when it is the only one"), bIsFoundAlone))
	{
		return false;
	}
	ChangeLater(*Map);
	const TArray<uint8> OfGuest = Map->ToBytes();
	TestTrue(TEXT("A newer version is written"), not Files.Write(TEXT("guest"), OfGuest).IsEmpty());
	TestTrue(TEXT("The newer version is found"), WorldBuilderCoopMaps::Load(MakeChoice(*Map, OfGuest, GetLevel(*Landscape)), Error).IsValid());
	Error = FText::GetEmpty();
	const bool bIsFound = WorldBuilderCoopMaps::Load(ChoiceOfHost, Error).IsValid();
	TestTrue(FString::Printf(TEXT("The exact file of the host is in the folder, beside a newer version, but the game says: %s"), *Error.ToString()),
	         bIsFound);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack5SaveBesideTest, "RTS.WorldBuilder.Attack5.SavingKeepsTheFileOfAFriend",
	WorldBuilderAttack5FolderPrivate::Flags)

/** The player works on a map while a friend sends a later version of it. Saving must not delete what the friend has sent. */
bool FWorldBuilderAttack5SaveBesideTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack5FolderPrivate;
	const FWorldBuilderLandscapeTheme* const Landscape = FindLandscape(0);
	if (not TestNotNull(TEXT("A landscape in the catalog"), Landscape))
	{
		return false;
	}
	const TSharedRef<FWorldBuilderDocument> Map = MakeCoopMap(Landscape->Id);
	FOwnFiles Files(Map->Header.Id);
	FText Error;
	const bool bIsSaved = WorldBuilderMapLibrary::Save(*Map, Error);
	const TArray<FWorldBuilderMapFile> Maps = WorldBuilderMapLibrary::ListMaps();
	const FWorldBuilderMapFile* const Own = Maps.FindByPredicate([&Map](const FWorldBuilderMapFile& File)
	{
		return File.Header.Id == Map->Header.Id;
	});
	if (not TestTrue(FString::Printf(TEXT("The map is saved. %s"), *Error.ToString()), bIsSaved && Own))
	{
		return false;
	}
	const FString OwnPath = Own->FilePath;
	Files.Paths.Add(OwnPath);

	FWorldBuilderDocument OfFriend = *Map;
	ChangeLater(OfFriend);
	const FString PathOfFriend = Files.Write(TEXT("friend"), OfFriend.ToBytes());
	TestFalse(TEXT("The file of the friend is written"), PathOfFriend.IsEmpty());
	Map->Header.Description = TEXT("Work of the player");
	TestTrue(TEXT("The map is saved again"), WorldBuilderMapLibrary::Save(*Map, Error));
	const bool bHasOwn = IFileManager::Get().FileExists(*OwnPath);
	const bool bHasFriend = not PathOfFriend.IsEmpty() && IFileManager::Get().FileExists(*PathOfFriend);
	TestTrue(TEXT("The file of the player is there"), bHasOwn);
	TestTrue(TEXT("Saving wrote the file of the player and deleted the later version of a friend, which nobody has opened"), bHasFriend);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack5DeleteTwiceTest, "RTS.WorldBuilder.Attack5.DeletedMapStaysAway",
	WorldBuilderAttack5FolderPrivate::Flags)

/** The list shows one map for two files of it. When the player deletes that map, it should not come back as an older version. */
bool FWorldBuilderAttack5DeleteTwiceTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack5FolderPrivate;
	const FWorldBuilderLandscapeTheme* const Landscape = FindLandscape(0);
	if (not TestNotNull(TEXT("A landscape in the catalog"), Landscape))
	{
		return false;
	}
	const TSharedRef<FWorldBuilderDocument> Map = MakeCoopMap(Landscape->Id);
	FOwnFiles Files(Map->Header.Id);
	const bool bHasOld = not Files.Write(TEXT("old"), Map->ToBytes()).IsEmpty();
	ChangeLater(*Map);
	const bool bHasNew = not Files.Write(TEXT("new"), Map->ToBytes()).IsEmpty();
	TestTrue(TEXT("Both files are written"), bHasOld && bHasNew);
	TestTrue(TEXT("The map is deleted"), WorldBuilderMapLibrary::Delete(Map->Header.Id));
	FText Error;
	const TSharedPtr<FWorldBuilderDocument> Again = WorldBuilderMapLibrary::LoadById(Map->Header.Id, Error);
	TestFalse(FString::Printf(TEXT("The deleted map is still in the list, with the description \"%s\" of its older file"),
	                          Again.IsValid() ? *Again->Header.Description : TEXT("")), Again.IsValid());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack5WrongLevelTest, "RTS.WorldBuilder.Attack5.ChoiceWithAnotherLandscape",
	WorldBuilderAttack5FolderPrivate::Flags)

/** The other PC says which level belongs to the map. The file knows that too, so a choice where they differ must be refused. */
bool FWorldBuilderAttack5WrongLevelTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack5FolderPrivate;
	const FWorldBuilderLandscapeTheme* const Landscape = FindLandscape(0);
	const FWorldBuilderLandscapeTheme* const Other = FindLandscape(1);
	if (not TestTrue(TEXT("Two landscapes in the catalog"), Landscape && Other))
	{
		return false;
	}
	const TSharedRef<FWorldBuilderDocument> Map = MakeCoopMap(Landscape->Id);
	const TArray<uint8> Bytes = Map->ToBytes();
	FOwnFiles Files(Map->Header.Id);
	const bool bIsWritten = not Files.Write(TEXT("only"), Bytes).IsEmpty();
	FText Error;
	const FRTSCoopCustomMap Right = MakeChoice(*Map, Bytes, GetLevel(*Landscape));
	TestTrue(TEXT("The right choice is accepted"), bIsWritten && WorldBuilderCoopMaps::Load(Right, Error).IsValid());
	const FRTSCoopCustomMap Wrong = MakeChoice(*Map, Bytes, GetLevel(*Other));
	TestTrue(TEXT("The lobby knows both levels"), Wrong.Legal() && Right.Package() != Wrong.Package());
	TestFalse(FString::Printf(TEXT("A map for %s is accepted with the level %s"), *Right.Package(), *Wrong.Package()),
	          WorldBuilderCoopMaps::Load(Wrong, Error).IsValid());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack5SecondMapTest, "RTS.WorldBuilder.Attack5.SavingAsAnotherMapKeepsTheFirst",
	WorldBuilderAttack5FolderPrivate::Flags)

/** A map that goes on as another one, with an id of its own, has no right to the file that it came from. */
bool FWorldBuilderAttack5SecondMapTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack5FolderPrivate;
	const FWorldBuilderLandscapeTheme* const Landscape = FindLandscape(0);
	if (not TestNotNull(TEXT("A landscape in the catalog"), Landscape))
	{
		return false;
	}
	const TSharedRef<FWorldBuilderDocument> Map = MakeCoopMap(Landscape->Id);
	FOwnFiles Files(Map->Header.Id);
	FText Error;
	TestTrue(TEXT("The first map is saved"), WorldBuilderMapLibrary::Save(*Map, Error));
	const FString First = Map->FilePath;
	Files.Paths.Add(First);
	Map->Header.Id = FGuid::NewGuid();
	Map->Header.Name = TEXT("WBAttack5 second");
	TestTrue(TEXT("The second map is saved"), WorldBuilderMapLibrary::Save(*Map, Error));
	Files.Paths.Add(Map->FilePath);
	TestTrue(TEXT("The first map is still there"), IFileManager::Get().FileExists(*First));

	// The same map under a new name does move.
	const FString Second = Map->FilePath;
	Map->Header.Name = TEXT("WBAttack5 third");
	TestTrue(TEXT("The second map is saved with a new name"), WorldBuilderMapLibrary::Save(*Map, Error));
	Files.Paths.Add(Map->FilePath);
	TestFalse(TEXT("Its file with the old name is gone"), IFileManager::Get().FileExists(*Second));
	TestTrue(TEXT("Its file with the new name is there"), IFileManager::Get().FileExists(*Map->FilePath));
	return true;
}

#endif
