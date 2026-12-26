// Copyright (C) Bas Blokzijl - All rights reserved.

// Attack round 23: the recovery copy when writing it goes wrong, and what restoring it does to the saved map. One test WRITES to
// Saved/CustomMaps: only files of a map that it has just made, which it deletes again.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "HAL/FileManager.h"
#include "Misc/DefinePrivateMemberPtr.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderMapLibrary.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderRecovery.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderAutosave.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderBrushSet.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderEditor.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderObjectStage.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderRoadMeshes.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderTerrain.h"

// UWorldBuilderEditor::Begin needs the landscape of a level; the autosave only asks whether these parts are there.
UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<UWorldBuilderTerrain>, GWorldBuilderAttack23Terrain, UWorldBuilderEditor, M_Terrain);
UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<AWorldBuilderObjectStage>, GWorldBuilderAttack23Stage, UWorldBuilderEditor, M_Stage);
UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<AWorldBuilderRoadMeshes>, GWorldBuilderAttack23Roads, UWorldBuilderEditor, M_RoadMeshes);
UE_DEFINE_PRIVATE_MEMBER_PTR(TSharedPtr<FWorldBuilderDocument>, GWorldBuilderAttack23Document, UWorldBuilderEditor, M_Document);

namespace WorldBuilderAttack23RecoveryPrivate
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	/** An empty folder of this test alone, which disappears with it. */
	struct FTestFolder
	{
		FString Path;

		explicit FTestFolder(const TCHAR* const Name)
			: Path(FPaths::AutomationTransientDir() / Name)
		{
			Clear();
		}

		~FTestFolder() { Clear(); }

		FTestFolder(const FTestFolder&) = delete;
		FTestFolder& operator=(const FTestFolder&) = delete;

		void Clear() const
		{
			constexpr bool bMustExist = false;
			constexpr bool bWithContent = true;
			(void)IFileManager::Get().DeleteDirectory(*Path, bMustExist, bWithContent);
		}
	};

	FWorldBuilderDocument MakeMap(const FString& Name)
	{
		constexpr int32 Quads = WorldBuilderLimits::SmallMapComponents * WorldBuilderLimits::ComponentQuads;
		FWorldBuilderDocument Map = *FWorldBuilderDocument::MakeNew(Name, TEXT("Test"), WorldBuilderLimits::SmallMapComponents);
		Map.Terrain.Initialise(FIntPoint(Quads, Quads), {FName(TEXT("Grass"))});
		return Map;
	}

	/** @return An editor with a new map that has a change which is not saved. */
	UWorldBuilderEditor& MakeChangedEditor()
	{
		UWorldBuilderEditor& Editor = *NewObject<UWorldBuilderEditor>(GetTransientPackage());
		const TSharedRef<FWorldBuilderDocument> Map = MakeShared<FWorldBuilderDocument>(MakeMap(TEXT("WBAttack23 autosave")));
		UWorldBuilderTerrain* const Terrain = NewObject<UWorldBuilderTerrain>(GetTransientPackage());
		Terrain->GetMutableData() = Map->Terrain;
		Editor.*GWorldBuilderAttack23Terrain = Terrain;
		Editor.*GWorldBuilderAttack23Stage = NewObject<AWorldBuilderObjectStage>(GetTransientPackage());
		Editor.*GWorldBuilderAttack23Roads = NewObject<AWorldBuilderRoadMeshes>(GetTransientPackage());
		Editor.*GWorldBuilderAttack23Document = Map.ToSharedPtr();
		Editor.MarkChanged();
		return Editor;
	}

	/** Lets the time of the builder pass, one second in each frame. @return The time after it. */
	double PassTime(FWorldBuilderAutosave& Autosave, UWorldBuilderEditor& Editor, FWorldBuilderRecovery& Recovery, const double From,
	                const double Seconds)
	{
		double Now = From;
		for (; Now < From + Seconds; Now += 1.0)
		{
			Autosave.Tick(Editor, Recovery, Now);
		}
		Recovery.FinishWriting();
		return Now;
	}

	/** The files of one new map in the folder of the player; they go away with this. */
	struct FMapFiles
	{
		FString Id;

		explicit FMapFiles(const FGuid& MapId)
			: Id(MapId.ToString(EGuidFormats::Digits))
		{
		}

		~FMapFiles()
		{
			for (const FString& Path : ListPaths())
			{
				(void)IFileManager::Get().Delete(*Path, false, true, true);
			}
		}

		FMapFiles(const FMapFiles&) = delete;
		FMapFiles& operator=(const FMapFiles&) = delete;

		TArray<FString> ListPaths() const
		{
			const FString Folder = WorldBuilderMapLibrary::GetFolder();
			TArray<FString> Paths;
			IFileManager::Get().FindFiles(Paths, *(Folder / FString::Printf(TEXT("*%s*"), *Id)), true, false);
			for (FString& Path : Paths)
			{
				Path = Folder / Path;
			}
			return Paths;
		}

		FString DescribeVersions() const
		{
			TArray<FString> Versions;
			for (const FString& Path : ListPaths())
			{
				TArray<uint8> Bytes;
				FWorldBuilderMapHeader Header;
				const bool bIsRead = FFileHelper::LoadFileToArray(Bytes, *Path) && FWorldBuilderDocument::ReadHeader(Bytes, Header);
				Versions.Add(bIsRead ? Header.Description : FString(TEXT("(damaged)")));
			}
			Versions.Sort();
			return FString::Join(Versions, TEXT(" | "));
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack23AutosaveTest, "RTS.WorldBuilder.Attack23.AutosaveTriesAgainWhenTheDiskWasFull",
	WorldBuilderAttack23RecoveryPrivate::Flags)

/**
 * The disk is full for a moment, or another program is in the way, just when the recovery copy is written. A minute later there is room again.
 * The builder counts these changes as kept and does not try again before the next change; when the game crashes, there is no copy.
 */
bool FWorldBuilderAttack23AutosaveTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack23RecoveryPrivate;
	constexpr double SecondsPerCopy = FWorldBuilderAutosave::IntervalSeconds + 2.0;
	constexpr double LaterCopies = 5.0;
	const FTestFolder Folder(TEXT("WBAttack23_Autosave"));
	UWorldBuilderEditor& Editor = MakeChangedEditor();
	FWorldBuilderRecovery Recovery(Folder.Path);
	FWorldBuilderAutosave Autosave;
	// No file can be written where a folder has the name.
	const FString Obstacle = Recovery.GetFilePath() + TEXT(".tmp");
	constexpr bool bWithParents = true;
	TestTrue(TEXT("Something is in the way of the copy"), IFileManager::Get().MakeDirectory(*Obstacle, bWithParents));
	const double Now = PassTime(Autosave, Editor, Recovery, 0.0, SecondsPerCopy);
	TestFalse(TEXT("The first copy cannot be written"), FPaths::FileExists(Recovery.GetFilePath()));

	constexpr bool bMustExist = false;
	TestTrue(TEXT("The way is free again"), IFileManager::Get().DeleteDirectory(*Obstacle, bMustExist));
	PassTime(Autosave, Editor, Recovery, Now, SecondsPerCopy * LaterCopies);
	TestTrue(FString::Printf(TEXT("There is a recovery copy of the unsaved changes %.0f minutes after the way was free"),
	                         FTimespan::FromSeconds(SecondsPerCopy * LaterCopies).GetTotalMinutes()),
	         FPaths::FileExists(Recovery.GetFilePath()));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack23CopyPowerCutTest, "RTS.WorldBuilder.Attack23.PowerCutWhileTheCopyIsWritten",
	WorldBuilderAttack23RecoveryPrivate::Flags)

/**
 * The power fails while a second recovery copy takes the place of the first. The new one holds only zeros, the first one lies whole beside it.
 * The builder deletes the whole one before it looks whether the new one can be opened, so it offers nothing.
 */
bool FWorldBuilderAttack23CopyPowerCutTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack23RecoveryPrivate;
	const FTestFolder Folder(TEXT("WBAttack23_PowerCut"));
	FString Copy;
	{
		FWorldBuilderRecovery Dead(Folder.Path);
		Dead.Write(MakeMap(TEXT("WBAttack23 whole")));
		Dead.FinishWriting();
		Copy = Dead.GetFilePath();
	}
	const FString Backup = Copy + TEXT(".bak");
	const bool bIsCopied = IFileManager::Get().Copy(*Backup, *Copy) == COPY_OK;
	TArray<uint8> Zeros;
	Zeros.SetNumZeroed(static_cast<int32>(FMath::Max<int64>(IFileManager::Get().FileSize(*Copy), 1)));
	if (not TestTrue(TEXT("The files are as the power cut left them"), bIsCopied && FFileHelper::SaveArrayToFile(Zeros, *Copy)))
	{
		return false;
	}
	FWorldBuilderRecovery Game(Folder.Path);
	const FWorldBuilderRecovery::FLeftCopy* const Left = Game.FindLeftCopy();
	TestEqual(FString::Printf(TEXT("The map that is offered after the power cut (the whole copy is %s)"),
	                          FPaths::FileExists(Backup) ? TEXT("still there") : TEXT("deleted")),
	          Left ? *Left->Document->Header.Name : TEXT("(none)"), TEXT("WBAttack23 whole"));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack23OlderCopyTest, "RTS.WorldBuilder.Attack23.RestoredCopyKeepsALaterSave",
	WorldBuilderAttack23RecoveryPrivate::Flags)

/**
 * One game crashed, and in another one the player has saved the same map since. The dialog says "The saved map is newer"; the player still
 * restores the copy, to look, and saves it. The later save must not be lost, also when the file has the same name.
 */
bool FWorldBuilderAttack23OlderCopyTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack23RecoveryPrivate;
	const FTestFolder Folder(TEXT("WBAttack23_Older"));
	FWorldBuilderDocument Map = MakeMap(TEXT("WBAttack23 older copy"));
	const FMapFiles Files(Map.Header.Id);
	FText Error;
	const bool bIsSaved = WorldBuilderMapLibrary::Save(Map, Error);
	FWorldBuilderDocument Unsaved = Map;
	Unsaved.Header.Description = TEXT("from the crash");
	const FString Copy = Folder.Path / TEXT("WBAttack23.rwbcopy");
	const bool bIsWritten = WorldBuilderMapLibrary::WriteFile(Copy, Unsaved.ToBytes());
	Map.Header.Description = TEXT("saved later");
	const bool bIsSavedLater = WorldBuilderMapLibrary::Save(Map, Error);
	const TSharedPtr<FWorldBuilderDocument> Restored = WorldBuilderMapLibrary::Load(Copy, Error);
	if (not TestTrue(TEXT("The map is saved twice and the copy opens"), bIsSaved && bIsWritten && bIsSavedLater && Restored.IsValid()))
	{
		return false;
	}
	TestTrue(TEXT("The restored map is saved"), WorldBuilderMapLibrary::Save(*Restored, Error));
	TestEqual(TEXT("The versions on the disk after the restored copy was saved"), *Files.DescribeVersions(), TEXT("from the crash | saved later"));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack23BrushSetTest, "RTS.WorldBuilder.Attack23.ForgottenBrushSetStaysAway",
	WorldBuilderAttack23RecoveryPrivate::Flags)

/**
 * The player removes the last brush set. What an earlier save of the sets has left beside the file, because its last step did not happen, takes
 * the place of the deleted file: the next time the builder opens, the set is back.
 */
bool FWorldBuilderAttack23BrushSetTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack23RecoveryPrivate;
	const FTestFolder Folder(TEXT("WBAttack23_Sets"));
	const FString Path = Folder.Path / TEXT("BrushSets.txt");
	const TArray<FWorldBuilderBrushSet> Sets = {{TEXT("Forest"), {FName(TEXT("tree")), FName(TEXT("bush"))}}};
	const bool bIsSaved = WorldBuilderBrushSets::Save(Path, Sets);
	const bool bIsLeft = IFileManager::Get().Copy(*(Path + TEXT(".bak")), *Path) == COPY_OK;
	if (not TestTrue(TEXT("The set and what is left of an earlier save are there"), bIsSaved && bIsLeft))
	{
		return false;
	}
	TestTrue(TEXT("The last set is removed"), WorldBuilderBrushSets::Save(Path, {}));
	TestEqual(TEXT("Brush sets after the player removed the last one"), WorldBuilderBrushSets::Load(Path).Num(), 0);
	return true;
}

#endif
