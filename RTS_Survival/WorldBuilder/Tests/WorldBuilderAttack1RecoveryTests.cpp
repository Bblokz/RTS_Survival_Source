// Copyright (C) Bas Blokzijl - All rights reserved.

// Attack round 1: recovery copies that a crash or a power cut left in pieces.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderRecovery.h"

namespace WorldBuilderAttack1RecoveryPrivate
{
	/** An empty folder of this test alone, which disappears with it. */
	struct FAttackFolder
	{
		explicit FAttackFolder(const TCHAR* const Name)
			: Path(FPaths::ProjectSavedDir() / TEXT("WorldBuilder") / TEXT("RecoveryUnitTest") / Name)
		{
			Clear();
		}

		~FAttackFolder() { Clear(); }

		void Clear() const
		{
			constexpr bool bMustExist = false;
			constexpr bool bWithContent = true;
			IFileManager::Get().DeleteDirectory(*Path, bMustExist, bWithContent);
		}

		FString Path;
	};

	/** @return The path of the copy that a game left when it died. */
	FString LeaveCopy(const FAttackFolder& Folder)
	{
		FWorldBuilderRecovery Game(Folder.Path);
		Game.Write(FWorldBuilderDocument(*FWorldBuilderDocument::MakeNew(TEXT("Attack"), TEXT("Test"), WorldBuilderLimits::SmallMapComponents)));
		Game.FinishWriting();
		return Game.GetFilePath();
	}
}

/** @brief A copy that ends in its header can never be opened by any game, so it must go away like every other damaged one. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack1ShortCopyTest, "RTS.WorldBuilder.Attack1.ShortRecoveryCopyGoesAway",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderAttack1ShortCopyTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack1RecoveryPrivate;
	// Behind the kind of file and its version, in the middle of the id of the map.
	constexpr int32 InHeader = 20;
	for (const int32 Length : {InHeader, 0})
	{
		const FAttackFolder Folder(TEXT("Attack1Short"));
		const FString Copy = LeaveCopy(Folder);
		TArray<uint8> Bytes;
		if (not TestTrue(TEXT("The copy is written"), FFileHelper::LoadFileToArray(Bytes, *Copy) && Bytes.Num() > InHeader))
		{
			return false;
		}
		Bytes.SetNum(Length);
		FFileHelper::SaveArrayToFile(Bytes, *Copy);
		FWorldBuilderRecovery Game(Folder.Path);
		TestNull(FString::Printf(TEXT("A copy of which only %d bytes are left is not offered"), Length), Game.FindLeftCopy());
		TestFalse(FString::Printf(TEXT("A copy of which only %d bytes are left stays on the disk for ever; damaged copies are to be deleted"), Length),
		          FPaths::FileExists(Copy));
	}
	return true;
}

/** @brief A whole copy of a newer game must survive a look by this one. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack1NewerCopyTest, "RTS.WorldBuilder.Attack1.NewerRecoveryCopyStays",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderAttack1NewerCopyTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack1RecoveryPrivate;
	constexpr int32 NewerVersion = 999;
	const FAttackFolder Folder(TEXT("Attack1Newer"));
	const FString Copy = LeaveCopy(Folder);
	TArray<uint8> Bytes;
	FFileHelper::LoadFileToArray(Bytes, *Copy);
	if (not TestTrue(TEXT("The copy is written"), Bytes.Num() > static_cast<int32>(sizeof(uint32) + sizeof(NewerVersion))))
	{
		return false;
	}
	FMemory::Memcpy(&Bytes[sizeof(uint32)], &NewerVersion, sizeof(NewerVersion));
	FFileHelper::SaveArrayToFile(Bytes, *Copy);
	FWorldBuilderRecovery Game(Folder.Path);
	TestNull(TEXT("A copy of a newer game is not offered"), Game.FindLeftCopy());
	TestTrue(TEXT("A copy of a newer game stays for that game"), FPaths::FileExists(Copy));
	return true;
}

#endif
