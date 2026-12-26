// Copyright (C) Bas Blokzijl - All rights reserved.

// Attack round 23: the folder with maps when a friend, a second game or another program works in it too. WRITES to Saved/CustomMaps, as the
// other tests of maps do: only files of maps that it has just made, with their new id in the name, which it deletes again.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "GenericPlatform/GenericPlatformFile.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformFileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderMapLibrary.h"

namespace WorldBuilderAttack23LibraryPrivate
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	const TCHAR* const BackupExtension = TEXT(".bak");

	/** Files that are in use make the engine log errors and warnings; whether the game copes is what the test checks itself. */
	class FQuietTest : public FAutomationTestBase
	{
	public:
		FQuietTest(const FString& Name, const bool bIsComplex)
			: FAutomationTestBase(Name, bIsComplex)
		{
		}

		virtual bool SuppressLogErrors() override { return true; }
		virtual bool SuppressLogWarnings() override { return true; }
	};

	/** A new map and its files in the folder of the player: all whose name has the id of the map. They go away with this. */
	struct FOwnMap
	{
		TSharedRef<FWorldBuilderDocument> Map;
		FString Id;

		explicit FOwnMap(const FString& Name)
			: Map(FWorldBuilderDocument::MakeNew(Name, TEXT("Test"), WorldBuilderLimits::SmallMapComponents))
			, Id(Map->Header.Id.ToString(EGuidFormats::Digits))
		{
			constexpr int32 Quads = WorldBuilderLimits::SmallMapComponents * WorldBuilderLimits::ComponentQuads;
			Map->Terrain.Initialise(FIntPoint(Quads, Quads), {FName(TEXT("Grass"))});
		}

		~FOwnMap()
		{
			constexpr bool bMustExist = false;
			constexpr bool bAlsoReadOnly = true;
			constexpr bool bIsQuiet = true;
			for (const FString& Path : ListPaths(TEXT("")))
			{
				(void)IFileManager::Get().Delete(*Path, bMustExist, bAlsoReadOnly, bIsQuiet);
			}
		}

		FOwnMap(const FOwnMap&) = delete;
		FOwnMap& operator=(const FOwnMap&) = delete;

		TArray<FString> ListPaths(const TCHAR* const Ending) const
		{
			constexpr bool bFiles = true;
			constexpr bool bFolders = false;
			const FString Folder = WorldBuilderMapLibrary::GetFolder();
			TArray<FString> Names;
			IFileManager::Get().FindFiles(Names, *(Folder / FString::Printf(TEXT("*%s*%s"), *Id, Ending)), bFiles, bFolders);
			TArray<FString> Paths;
			for (const FString& Name : Names)
			{
				Paths.Add(Folder / Name);
			}
			return Paths;
		}

		/** @return The descriptions of all versions of the map that are on the disk, read without the library. */
		TArray<FString> ListVersions() const
		{
			TArray<FString> Versions;
			for (const FString& Path : ListPaths(TEXT(".rwbmap")))
			{
				TArray<uint8> Bytes;
				FWorldBuilderMapHeader Header;
				const bool bIsRead = FFileHelper::LoadFileToArray(Bytes, *Path) && FWorldBuilderDocument::ReadHeader(Bytes, Header);
				Versions.Add(bIsRead ? Header.Description : FString(TEXT("(damaged)")));
			}
			Versions.Sort();
			return Versions;
		}

		FString DescribeVersions() const { return FString::Join(ListVersions(), TEXT(" | ")); }

		/** Saves the map as the builder does. */
		bool Save(const TCHAR* const Description) const
		{
			FText Error;
			Map->Header.Description = Description;
			return WorldBuilderMapLibrary::Save(*Map, Error);
		}

		/** Writes the map as a friend has changed it. @param Ahead How much later than the last save of the player. */
		bool WriteOfFriend(const FString& Path, const TCHAR* const Description, const FTimespan& Ahead) const
		{
			FWorldBuilderDocument Version = *Map;
			Version.Header.Description = Description;
			Version.Header.SavedAt += Ahead;
			return WorldBuilderMapLibrary::WriteFile(Path, Version.ToBytes());
		}

		/** @return Whether the list of maps shows this one. */
		bool GetIsInList() const
		{
			return WorldBuilderMapLibrary::ListMaps().ContainsByPredicate([this](const FWorldBuilderMapFile& File)
			{
				return File.Header.Id == Map->Header.Id;
			});
		}
	};

	/** What a save leaves when the game stops before its last step, or when a virus scanner still reads the set aside file. */
	bool LeaveBackup(const FString& Path)
	{
		return IFileManager::Get().Copy(*(Path + BackupExtension), *Path) == COPY_OK;
	}

	/** Holds a file as a program does that lets nobody else read it. The content stays as it is. */
	TUniquePtr<IFileHandle> HoldAlone(const FString& Path)
	{
		constexpr bool bAppend = true;
		constexpr bool bOthersMayRead = false;
		return TUniquePtr<IFileHandle>(FPlatformFileManager::Get().GetPlatformFile().OpenWrite(*Path, bAppend, bOthersMayRead));
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack23ClockTest, "RTS.WorldBuilder.Attack23.TheSavedMapIsTheOneThatIsPlayed",
	WorldBuilderAttack23LibraryPrivate::Flags)

/**
 * A friend, whose clock is ten minutes fast, puts a version of the map in the folder. The player goes on with the own version and presses
 * "Save and play the map". The lobby and the match take the file with the latest time: they play the map of the friend.
 */
bool FWorldBuilderAttack23ClockTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack23LibraryPrivate;
	constexpr double MinutesAhead = 10.0;
	const FOwnMap Own(TEXT("WBAttack23 clock"));
	const FString OfFriend = WorldBuilderMapLibrary::GetFolder() / FString::Printf(TEXT("WBAttack23_friend_%s.rwbmap"), *Own.Id);
	const FTimespan Ahead = FTimespan::FromMinutes(MinutesAhead);
	const bool bIsReady = Own.Save(TEXT("own, first")) && Own.WriteOfFriend(OfFriend, TEXT("of the friend"), Ahead);
	if (not TestTrue(TEXT("Both files are written"), bIsReady))
	{
		return false;
	}
	TestTrue(TEXT("The map is saved again"), Own.Save(TEXT("own, just saved")));
	FText Error;
	const TSharedPtr<FWorldBuilderDocument> Played = WorldBuilderMapLibrary::LoadById(Own.Map->Header.Id, Error);
	TestEqual(TEXT("The player has just saved and starts the match. It plays the version"),
	          Played.IsValid() ? *Played->Header.Description : TEXT("(none)"), TEXT("own, just saved"));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack23SameNameTest, "RTS.WorldBuilder.Attack23.FileOfAFriendWithTheSameName",
	WorldBuilderAttack23LibraryPrivate::Flags)

/**
 * The file of a map has the same name on both PCs, so the later version of a friend takes the place of the own file when it is copied to
 * the folder. The player still has the map open and saves it: the work of the friend is gone, and nobody has asked or said anything.
 */
bool FWorldBuilderAttack23SameNameTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack23LibraryPrivate;
	constexpr double MinutesLater = 1.0;
	const FOwnMap Own(TEXT("WBAttack23 same name"));
	const bool bIsSaved = Own.Save(TEXT("own, first"));
	const FTimespan Later = FTimespan::FromMinutes(MinutesLater);
	if (not TestTrue(TEXT("Both versions are written"), bIsSaved && Own.WriteOfFriend(Own.Map->FilePath, TEXT("of the friend"), Later)))
	{
		return false;
	}
	(void)Own.Save(TEXT("own, later"));
	TestTrue(FString::Printf(TEXT("The version of the friend is still there after the player saved; there is only: %s"), *Own.DescribeVersions()),
	         Own.ListVersions().Contains(TEXT("of the friend")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack23TwoGamesTest, "RTS.WorldBuilder.Attack23.TwoGamesSaveTheSameMap",
	WorldBuilderAttack23LibraryPrivate::Flags)

/**
 * The game runs twice, and both builders opened the last map by themselves. The player works in the first one and saves, and later presses
 * Save in the second one. That one has never seen the work of the first, and writes over it without a word.
 */
bool FWorldBuilderAttack23TwoGamesTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack23LibraryPrivate;
	const FOwnMap Own(TEXT("WBAttack23 two games"));
	FText Error;
	const bool bIsSaved = Own.Save(TEXT("the start"));
	const TSharedPtr<FWorldBuilderDocument> First = WorldBuilderMapLibrary::Load(Own.Map->FilePath, Error);
	const TSharedPtr<FWorldBuilderDocument> Second = WorldBuilderMapLibrary::Load(Own.Map->FilePath, Error);
	if (not TestTrue(TEXT("The map opens in both games"), bIsSaved && First.IsValid() && Second.IsValid()))
	{
		return false;
	}
	First->Header.Description = TEXT("work of an evening");
	TestTrue(TEXT("The first game saves"), WorldBuilderMapLibrary::Save(*First, Error));
	Second->Header.Description = TEXT("one small change");
	(void)WorldBuilderMapLibrary::Save(*Second, Error);
	TestTrue(FString::Printf(TEXT("What the first game saved is still on the disk after the second one saved; there is only: %s"),
	                         *Own.DescribeVersions()), Own.ListVersions().Contains(TEXT("work of an evening")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack23DeleteTest, "RTS.WorldBuilder.Attack23.DeletedMapDoesNotComeBackFromItsBackup",
	WorldBuilderAttack23LibraryPrivate::Flags)

/**
 * A save sets the old file aside and deletes it at the end. When that last step did not happen, the set aside file stays unnoticed. The player
 * deletes the map ("You cannot undo this"), and the next look at the list brings the old version back.
 */
bool FWorldBuilderAttack23DeleteTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack23LibraryPrivate;
	const FOwnMap Own(TEXT("WBAttack23 deleted"));
	if (not TestTrue(TEXT("The map and what is left of an earlier save are there"), Own.Save(TEXT("old")) && LeaveBackup(Own.Map->FilePath)))
	{
		return false;
	}
	TestTrue(TEXT("The map is in the list"), Own.GetIsInList());
	TestTrue(TEXT("The map is deleted"), WorldBuilderMapLibrary::Delete(Own.Map->Header.Id));
	TestFalse(TEXT("The list shows the map that the player has just deleted"), Own.GetIsInList());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack23RenameTest, "RTS.WorldBuilder.Attack23.RenamedMapLeavesNoSecondVersion",
	WorldBuilderAttack23LibraryPrivate::Flags)

/** The same with a new name for the map: saving moves it to a new file, and the old one comes back beside it as a second version. */
bool FWorldBuilderAttack23RenameTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack23LibraryPrivate;
	const FOwnMap Own(TEXT("WBAttack23 old name"));
	if (not TestTrue(TEXT("The map and what is left of an earlier save are there"), Own.Save(TEXT("old")) && LeaveBackup(Own.Map->FilePath)))
	{
		return false;
	}
	Own.Map->Header.Name = TEXT("WBAttack23 new name");
	TestTrue(TEXT("The map is saved with a new name"), Own.Save(TEXT("new")));
	TestTrue(TEXT("The map is in the list"), Own.GetIsInList());
	TestEqual(FString::Printf(TEXT("Files of the map after it got a new name (%s)"), *Own.DescribeVersions()), Own.ListVersions().Num(), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack23CaseTest, "RTS.WorldBuilder.Attack23.NewNameWithOtherCapitals",
	WorldBuilderAttack23LibraryPrivate::Flags)

/** Only the capitals of the name change. For Windows the old and the new file are one, so deleting "the old one" would delete the map. */
bool FWorldBuilderAttack23CaseTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack23LibraryPrivate;
	const FOwnMap Own(TEXT("WBAttack23 bridge"));
	const bool bIsSaved = Own.Save(TEXT("old"));
	Own.Map->Header.Name = TEXT("WBAttack23 BRIDGE");
	TestTrue(TEXT("The map is saved twice"), bIsSaved && Own.Save(TEXT("new")));
	TestEqual(TEXT("The versions on the disk after a save with other capitals"), *Own.DescribeVersions(), TEXT("new"));
	return true;
}

IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack23HeldListTest, WorldBuilderAttack23LibraryPrivate::FQuietTest,
	"RTS.WorldBuilder.Attack23.MapComesBackWhenItsFileIsFree", WorldBuilderAttack23LibraryPrivate::Flags)

/**
 * The player opens the list just while another program (a virus scanner, a backup) holds a map file. The map is not in the list, which is fair.
 * But when the file is free again the map stays away until the game restarts, because the list remembers that it could not be read.
 */
bool FWorldBuilderAttack23HeldListTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack23LibraryPrivate;
	const FOwnMap Own(TEXT("WBAttack23 held"));
	if (not TestTrue(TEXT("The map is saved"), Own.Save(TEXT("own"))))
	{
		return false;
	}
	TUniquePtr<IFileHandle> Held = HoldAlone(Own.Map->FilePath);
	if (not TestTrue(TEXT("The other program holds the file"), Held.IsValid()))
	{
		return false;
	}
	(void)Own.GetIsInList();
	Held.Reset();
	TestEqual(TEXT("The file is free and whole again; it holds the version"), *Own.DescribeVersions(), TEXT("own"));
	TestTrue(TEXT("The map is in the list again now that its file is free"), Own.GetIsInList());
	return true;
}

IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack23HeldSaveTest, WorldBuilderAttack23LibraryPrivate::FQuietTest,
	"RTS.WorldBuilder.Attack23.SaveWhileAScannerHoldsTheFile", WorldBuilderAttack23LibraryPrivate::Flags)

/**
 * The player saves twice, and at the second time a scanner still holds the new file. The game then no longer knows its own file and
 * writes a second one beside it. Deleting the map leaves the first, which is back in the list after a restart.
 */
bool FWorldBuilderAttack23HeldSaveTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack23LibraryPrivate;
	const FOwnMap Own(TEXT("WBAttack23 scanned"));
	const bool bIsSaved = Own.Save(TEXT("first"));
	TUniquePtr<IFileHandle> Held = HoldAlone(Own.Map->FilePath);
	if (not TestTrue(TEXT("The map is saved, and the scanner holds its file"), bIsSaved && Held.IsValid()))
	{
		return false;
	}
	// Whether this can work is up to the game; it says so when it does not.
	(void)Own.Save(TEXT("second"));
	Held.Reset();
	TestEqual(FString::Printf(TEXT("Files of the map after it was saved twice (%s)"), *Own.DescribeVersions()), Own.ListVersions().Num(), 1);
	(void)WorldBuilderMapLibrary::Delete(Own.Map->Header.Id);
	TestEqual(FString::Printf(TEXT("Files of the map after the player deleted it (%s)"), *Own.DescribeVersions()), Own.ListVersions().Num(), 0);
	return true;
}

IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack23BusyTest, WorldBuilderAttack23LibraryPrivate::FQuietTest,
	"RTS.WorldBuilder.Attack23.SaveOfABusyFileDoesNotFreezeTheGame", WorldBuilderAttack23LibraryPrivate::Flags)

/**
 * Another program reads the map file, for example to send it to a friend, while the player presses Save. That may fail with a message,
 * but the game stands still for five seconds first: the engine tries to move a file eleven times, with half a second in between.
 */
bool FWorldBuilderAttack23BusyTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack23LibraryPrivate;
	constexpr double LongestSeconds = 2.0;
	const FOwnMap Own(TEXT("WBAttack23 busy"));
	const bool bIsSaved = Own.Save(TEXT("first"));
	const FString Path = Own.Map->FilePath;
	const FDateTime SavedAt = Own.Map->Header.SavedAt;
	TUniquePtr<IFileHandle> Reader(FPlatformFileManager::Get().GetPlatformFile().OpenRead(*Path));
	if (not TestTrue(TEXT("The map is saved, and another program reads its file"), bIsSaved && Reader.IsValid()))
	{
		return false;
	}
	const double Start = FPlatformTime::Seconds();
	const bool bIsSavedAgain = Own.Save(TEXT("second"));
	const double Seconds = FPlatformTime::Seconds() - Start;
	TestTrue(FString::Printf(TEXT("Saving a map whose file is in use holds up the game for %.1f s; at most %.1f s is expected"), Seconds,
	                         LongestSeconds), Seconds <= LongestSeconds);
	const bool bIsAsBefore = Own.Map->FilePath == Path && Own.Map->Header.SavedAt == SavedAt && Own.ListVersions().Contains(TEXT("first"));
	TestTrue(TEXT("The map is saved, or everything is as it was"), bIsSavedAgain ? Own.ListVersions().Contains(TEXT("second")) : bIsAsBefore);
	Reader.Reset();
	TestTrue(TEXT("The next save works"), Own.Save(TEXT("third")) && Own.ListVersions().Contains(TEXT("third")));
	TestEqual(TEXT("Files that the saves have left, also the temporary ones"), Own.ListPaths(TEXT("")).Num(), 1);
	return true;
}

IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack23ReadOnlyTest, WorldBuilderAttack23LibraryPrivate::FQuietTest,
	"RTS.WorldBuilder.Attack23.ReadOnlyMapCanBeDeleted", WorldBuilderAttack23LibraryPrivate::Flags)

/**
 * A map file that came from a disc or an archive can be read-only. The player presses "Delete map" and the dialog says that it is deleted from
 * the computer, but it stays in the list, without a message.
 */
bool FWorldBuilderAttack23ReadOnlyTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack23LibraryPrivate;
	const FOwnMap Own(TEXT("WBAttack23 read only"));
	constexpr bool bIsReadOnly = true;
	const bool bIsSaved = Own.Save(TEXT("own"));
	if (not TestTrue(TEXT("The map is saved and made read-only"),
	                 bIsSaved && FPlatformFileManager::Get().GetPlatformFile().SetReadOnly(*Own.Map->FilePath, bIsReadOnly)))
	{
		return false;
	}
	(void)WorldBuilderMapLibrary::Delete(Own.Map->Header.Id);
	TestFalse(TEXT("The read-only map is still in the list after the player deleted it"), Own.GetIsInList());
	return true;
}

IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack23PowerCutTest, WorldBuilderAttack23LibraryPrivate::FQuietTest,
	"RTS.WorldBuilder.Attack23.PowerCutWhileSaving", WorldBuilderAttack23LibraryPrivate::Flags)

/**
 * The power fails while the map is saved. Windows has moved the new file into place but not yet written what is in it, so it holds only
 * zeros. The version from before is whole and lies beside it; the game does not look at it, and the player finds no map.
 */
bool FWorldBuilderAttack23PowerCutTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack23LibraryPrivate;
	const FOwnMap Own(TEXT("WBAttack23 power cut"));
	const bool bIsReady = Own.Save(TEXT("before")) && LeaveBackup(Own.Map->FilePath);
	TArray<uint8> Zeros;
	Zeros.SetNumZeroed(static_cast<int32>(IFileManager::Get().FileSize(*Own.Map->FilePath)));
	if (not TestTrue(TEXT("The files are as the power cut left them"), bIsReady && FFileHelper::SaveArrayToFile(Zeros, *Own.Map->FilePath)))
	{
		return false;
	}
	FText Error;
	const TSharedPtr<FWorldBuilderDocument> Found = WorldBuilderMapLibrary::LoadById(Own.Map->Header.Id, Error);
	TestEqual(FString::Printf(TEXT("The version that the player finds after the power cut (%s)"), *Error.ToString()),
	          Found.IsValid() ? *Found->Header.Description : TEXT("(none)"), TEXT("before"));
	return true;
}

#endif
