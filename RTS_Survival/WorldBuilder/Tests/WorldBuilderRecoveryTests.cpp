// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderRecovery.h"

namespace WorldBuilderRecoveryTestsPrivate
{
	/** An empty folder that disappears with the test. */
	struct FTestFolder
	{
		explicit FTestFolder(const TCHAR* const Name)
			: Path(FPaths::ProjectSavedDir() / TEXT("WorldBuilder") / TEXT("RecoveryUnitTest") / Name)
		{
			Clear();
		}

		~FTestFolder() { Clear(); }

		void Clear() const
		{
			constexpr bool bMustExist = false;
			constexpr bool bWithContent = true;
			IFileManager::Get().DeleteDirectory(*Path, bMustExist, bWithContent);
		}

		TArray<FString> ListFiles() const
		{
			TArray<FString> Files;
			IFileManager::Get().FindFiles(Files, *(Path / TEXT("*.*")), true, false);
			return Files;
		}

		FString Path;
	};

	FWorldBuilderDocument MakeMap(const FString& Name)
	{
		constexpr int32 ComponentsPerSide = WorldBuilderLimits::SmallMapComponents;
		constexpr int32 Quads = ComponentsPerSide * WorldBuilderLimits::ComponentQuads;
		FWorldBuilderDocument Document = *FWorldBuilderDocument::MakeNew(Name, TEXT("Test"), ComponentsPerSide);
		Document.Terrain.Initialise(FIntPoint(Quads, Quads), {TEXT("Grass")});
		return Document;
	}

	/** @return The path of the copy that a game left when it died. */
	FString LeaveCopy(const FTestFolder& Folder, const FString& Name)
	{
		FWorldBuilderRecovery Game(Folder.Path);
		Game.Write(MakeMap(Name));
		Game.FinishWriting();
		return Game.GetFilePath();
	}

	FString GetLeftName(FWorldBuilderRecovery& Recovery)
	{
		const FWorldBuilderRecovery::FLeftCopy* const Left = Recovery.FindLeftCopy();
		return Left ? Left->Document->Header.Name : FString();
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderRecoveryLifeTest, "RTS.WorldBuilder.RecoveryLife",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderRecoveryLifeTest::RunTest(const FString&)
{
	using namespace WorldBuilderRecoveryTestsPrivate;
	const FTestFolder Folder(TEXT("Life"));
	FWorldBuilderRecovery First(Folder.Path);
	FWorldBuilderRecovery Second(Folder.Path);
	TestNotEqual(TEXT("Two games have files of their own"), First.GetFilePath(), Second.GetFilePath());
	TestNull(TEXT("Nothing to find in an empty folder"), Second.FindLeftCopy());

	const FWorldBuilderDocument Map = MakeMap(TEXT("Bridge"));
	First.Write(FWorldBuilderDocument(Map));
	First.FinishWriting();
	TestTrue(TEXT("The copy is written"), FPaths::FileExists(First.GetFilePath()));
	TestNotEqual(TEXT("No list of maps takes it for one"), FPaths::GetExtension(First.GetFilePath()), FString(TEXT("rwbmap")));
	TestNull(TEXT("A game that runs keeps its copy"), Second.FindLeftCopy());
	First.Remove();
	TestEqual(TEXT("A saved map leaves nothing"), Folder.ListFiles().Num(), 0);

	First.Write(FWorldBuilderDocument(Map));
	First.Abandon();
	const FWorldBuilderRecovery::FLeftCopy* const Left = Second.FindLeftCopy();
	TestNotNull(TEXT("The copy of a dead game is found"), Left);
	if (not Left)
	{
		return false;
	}
	TestTrue(TEXT("It knows its map"), Left->Document->Header.Id == Map.Header.Id);
	TestEqual(TEXT("It knows the name"), Left->Document->Header.Name, Map.Header.Name);
	TestTrue(TEXT("It knows that the map was never saved"), Left->Document->Header.SavedAt == FDateTime(0));
	TestNull(TEXT("Only one game offers it"), First.FindLeftCopy());

	Second.AdoptLeftCopy();
	TestNull(TEXT("A restored copy is not offered again"), Second.FindLeftCopy());
	TestTrue(TEXT("It stays until the map is saved"), FPaths::FileExists(Second.GetFilePath()));
	TestNull(TEXT("And belongs to the game that restored it"), First.FindLeftCopy());
	Second.Remove();
	TestEqual(TEXT("Then it is gone"), Folder.ListFiles().Num(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderRecoverySeveralTest, "RTS.WorldBuilder.RecoverySeveral",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderRecoverySeveralTest::RunTest(const FString&)
{
	using namespace WorldBuilderRecoveryTestsPrivate;
	const FTestFolder Folder(TEXT("Several"));
	const FString Old = LeaveCopy(Folder, TEXT("Old"));
	const FString New = LeaveCopy(Folder, TEXT("New"));
	IFileManager::Get().SetTimeStamp(*Old, FDateTime::UtcNow() - FTimespan::FromHours(1.0));
	FWorldBuilderRecovery Game(Folder.Path);
	TestEqual(TEXT("The newest comes first"), GetLeftName(Game), FString(TEXT("New")));
	Game.DiscardLeftCopy();
	TestFalse(TEXT("Discard deletes it"), FPaths::FileExists(New));
	TestEqual(TEXT("Then the other one"), GetLeftName(Game), FString(TEXT("Old")));
	TestEqual(TEXT("Without an answer it is offered again"), GetLeftName(Game), FString(TEXT("Old")));
	Game.DiscardLeftCopy();
	TestEqual(TEXT("Nothing is left"), Folder.ListFiles().Num(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderRecoveryDamagedTest, "RTS.WorldBuilder.RecoveryDamaged",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderRecoveryDamagedTest::RunTest(const FString&)
{
	using namespace WorldBuilderRecoveryTestsPrivate;
	const FTestFolder Folder(TEXT("Damaged"));
	FWorldBuilderRecovery Game(Folder.Path);

	const FString Cut = LeaveCopy(Folder, TEXT("Cut"));
	TArray<uint8> Bytes;
	FFileHelper::LoadFileToArray(Bytes, *Cut);
	constexpr int32 LostBytes = 40;
	TestTrue(TEXT("The copy has a body"), Bytes.Num() > LostBytes);
	Bytes.SetNum(FMath::Max(Bytes.Num() - LostBytes, 0));
	FFileHelper::SaveArrayToFile(Bytes, *Cut);
	TestNull(TEXT("A damaged copy is not offered"), Game.FindLeftCopy());
	TestFalse(TEXT("And goes away"), FPaths::FileExists(Cut));

	const FString Unknown = LeaveCopy(Folder, TEXT("Unknown"));
	FFileHelper::SaveStringToFile(TEXT("not a map"), *Unknown);
	TestNull(TEXT("What this version cannot read is not offered"), Game.FindLeftCopy());
	TestTrue(TEXT("But it stays, for a newer version"), FPaths::FileExists(Unknown));
	IFileManager::Get().Delete(*Unknown);

	const FString Halfway = LeaveCopy(Folder, TEXT("Halfway"));
	IFileManager::Get().Move(*(Halfway + TEXT(".bak")), *Halfway);
	TestEqual(TEXT("A write that was cut off costs nothing"), GetLeftName(Game), FString(TEXT("Halfway")));
	Game.DiscardLeftCopy();

	FFileHelper::SaveStringToFile(TEXT("x"), *(Folder.Path / TEXT("notes.txt")));
	TestNull(TEXT("Other files are left alone"), Game.FindLeftCopy());
	TestEqual(TEXT("Only that file is there"), Folder.ListFiles().Num(), 1);
	return true;
}

#endif
