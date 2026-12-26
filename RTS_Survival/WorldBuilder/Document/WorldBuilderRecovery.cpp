// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderRecovery.h"

#include "Async/Async.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformFileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "WorldBuilderDocument.h"
#include "WorldBuilderMapLibrary.h"

DEFINE_LOG_CATEGORY_STATIC(LogWorldBuilderRecovery, Log, All);

namespace WorldBuilderRecoveryPrivate
{
	const TCHAR* const FolderName = TEXT("Recovery");
	// Not that of a map, so that no list of maps takes a copy for one, wherever a player puts it.
	const TCHAR* const CopyExtension = TEXT(".rwbcopy");
	const TCHAR* const LockExtension = TEXT(".lock");

	void DeleteFile(const FString& FilePath)
	{
		constexpr bool bMustExist = false;
		constexpr bool bAlsoReadOnly = true;
		constexpr bool bIsQuiet = true;
		IFileManager::Get().Delete(*FilePath, bMustExist, bAlsoReadOnly, bIsQuiet);
	}

	/** Runs on another thread, with a map of its own. @return Whether the copy is on disk. */
	bool WriteCopy(const FWorldBuilderDocument& Document, const FString& FilePath)
	{
		const double StartSeconds = FPlatformTime::Seconds();
		const TArray<uint8> Bytes = Document.ToBytes();
		if (not WorldBuilderMapLibrary::WriteFile(FilePath, Bytes))
		{
			UE_LOG(LogWorldBuilderRecovery, Warning, TEXT("RTS_WORLDBUILDER could not write the recovery copy %s"), *FilePath);
			return false;
		}
		constexpr double Thousand = 1000.0;
		UE_LOG(LogWorldBuilderRecovery, Display, TEXT("RTS_WORLDBUILDER recovery copy written: %d bytes in %.0f ms"),
		       Bytes.Num(), (FPlatformTime::Seconds() - StartSeconds) * Thousand);
		return true;
	}
}

FWorldBuilderRecovery::FWorldBuilderRecovery(const FString& Folder)
	: M_Folder(Folder)
{
	M_Own.Name = FGuid::NewGuid().ToString(EGuidFormats::Digits);
}

FWorldBuilderRecovery::~FWorldBuilderRecovery()
{
	FinishWriting();
	Release(M_Left);
	Release(M_Own);
}

FString FWorldBuilderRecovery::GetDefaultFolder()
{
	return WorldBuilderMapLibrary::GetFolder() / WorldBuilderRecoveryPrivate::FolderName;
}

FString FWorldBuilderRecovery::MakePath(const FString& Name, const TCHAR* const Extension) const
{
	return M_Folder / Name + Extension;
}

FString FWorldBuilderRecovery::GetFilePath() const
{
	return MakePath(M_Own.Name, WorldBuilderRecoveryPrivate::CopyExtension);
}

// ---------------------------------------------------------------------------------------------------- Lock files

bool FWorldBuilderRecovery::Claim(const FString& Name, FClaim& OutClaim) const
{
	constexpr bool bAppend = false;
	// Windows then refuses the file to everyone else, this game included.
	constexpr bool bOthersMayRead = false;
	IPlatformFile& Files = FPlatformFileManager::Get().GetPlatformFile();
	Files.CreateDirectoryTree(*M_Folder);
	const FString LockPath = MakePath(Name, WorldBuilderRecoveryPrivate::LockExtension);
	OutClaim.Lock.Reset(Files.OpenWrite(*LockPath, bAppend, bOthersMayRead));
	OutClaim.Name = Name;
	return OutClaim.GetIsHeld();
}

void FWorldBuilderRecovery::Release(FClaim& Claim) const
{
	if (not Claim.GetIsHeld())
	{
		return;
	}
	Claim.Lock.Reset();
	WorldBuilderRecoveryPrivate::DeleteFile(MakePath(Claim.Name, WorldBuilderRecoveryPrivate::LockExtension));
}

// ------------------------------------------------------------------------------------------------- This game's copy

void FWorldBuilderRecovery::Write(FWorldBuilderDocument&& Document)
{
	FinishWriting();
	// Before the first byte, so that another game never sees the copy without its lock.
	if (not M_Own.GetIsHeld() && not Claim(FString(M_Own.Name), M_Own))
	{
		UE_LOG(LogWorldBuilderRecovery, Warning, TEXT("RTS_WORLDBUILDER could not make a recovery copy in %s"), *M_Folder);
		bM_HasFailed = true;
		return;
	}
	const TSharedRef<FWorldBuilderDocument> Kept = MakeShared<FWorldBuilderDocument>(MoveTemp(Document));
	M_Writing = Async(EAsyncExecution::ThreadPool, [Kept, FilePath = GetFilePath()]
	{
		return WorldBuilderRecoveryPrivate::WriteCopy(*Kept, FilePath);
	});
}

bool FWorldBuilderRecovery::GetIsWriting() const
{
	return M_Writing.IsValid() && not M_Writing.IsReady();
}

void FWorldBuilderRecovery::FinishWriting()
{
	if (M_Writing.IsValid())
	{
		bM_HasFailed = not M_Writing.Get();
		M_Writing = TFuture<bool>();
	}
}

bool FWorldBuilderRecovery::GetHasFailed() const
{
	return M_Writing.IsValid() ? M_Writing.IsReady() && not M_Writing.Get() : bM_HasFailed;
}

void FWorldBuilderRecovery::DeleteCopy(const FClaim& Claim) const
{
	WorldBuilderMapLibrary::DeleteWithLeftovers(MakePath(Claim.Name, WorldBuilderRecoveryPrivate::CopyExtension));
}

void FWorldBuilderRecovery::Remove()
{
	// A write that is still going on would bring the copy back.
	FinishWriting();
	if (not M_Own.GetIsHeld())
	{
		return;
	}
	DeleteCopy(M_Own);
	Release(M_Own);
}

void FWorldBuilderRecovery::Abandon()
{
	FinishWriting();
	Release(M_Own);
	M_Own.Name = FGuid::NewGuid().ToString(EGuidFormats::Digits);
}

// ------------------------------------------------------------------------------------------- What a dead game left

TArray<FString> FWorldBuilderRecovery::ListNames() const
{
	constexpr bool bFiles = true;
	constexpr bool bFolders = false;
	TArray<FString> FileNames;
	IFileManager::Get().FindFiles(FileNames, *(M_Folder / TEXT("*.*")), bFiles, bFolders);
	TSet<FString> Names;
	for (const FString& FileName : FileNames)
	{
		// The names of the games have no dot, and everything that belongs to one begins with its name.
		int32 Dot = INDEX_NONE;
		FGuid Id;
		if (FileName.FindChar(TEXT('.'), Dot) && FGuid::ParseExact(FileName.Left(Dot), EGuidFormats::Digits, Id))
		{
			Names.Add(FileName.Left(Dot));
		}
	}
	return Names.Array();
}

bool FWorldBuilderRecovery::ReadCopy(const FClaim& Claim, FLeftCopy& OutCopy) const
{
	const FString FilePath = MakePath(Claim.Name, WorldBuilderRecoveryPrivate::CopyExtension);
	WorldBuilderMapLibrary::RepairMapFile(FilePath);
	if (not IFileManager::Get().FileExists(*FilePath))
	{
		return false;
	}
	FText Error;
	OutCopy.Document = WorldBuilderMapLibrary::Load(FilePath, Error);
	OutCopy.WrittenAt = IFileManager::Get().GetTimeStamp(*FilePath);
	if (OutCopy.Document.IsValid())
	{
		return true;
	}
	UE_LOG(LogWorldBuilderRecovery, Display, TEXT("RTS_WORLDBUILDER recovery copy %s cannot be opened: %s"), *FilePath,
	       *Error.ToString());
	TArray<uint8> Bytes;
	const bool bIsDamaged = FFileHelper::LoadFileToArray(Bytes, *FilePath) && not FWorldBuilderDocument::GetMayBeOfNewerGame(Bytes);
	if (bIsDamaged)
	{
		// A newer version of the game can still open its own.
		WorldBuilderRecoveryPrivate::DeleteFile(FilePath);
	}
	return false;
}

const FWorldBuilderRecovery::FLeftCopy* FWorldBuilderRecovery::FindLeftCopy()
{
	Release(M_Left);
	M_LeftCopy = FLeftCopy();
	for (const FString& Name : ListNames())
	{
		FClaim Found;
		FLeftCopy Copy;
		if (not Claim(Name, Found))
		{
			// That game still runs.
			continue;
		}
		const bool bIsNewest = ReadCopy(Found, Copy) && (not M_Left.GetIsHeld() || Copy.WrittenAt > M_LeftCopy.WrittenAt);
		if (not bIsNewest)
		{
			Release(Found);
			continue;
		}
		Release(M_Left);
		M_Left = MoveTemp(Found);
		M_LeftCopy = MoveTemp(Copy);
	}
	return GetLeftCopy();
}

void FWorldBuilderRecovery::AdoptLeftCopy()
{
	if (not M_Left.GetIsHeld())
	{
		return;
	}
	Remove();
	M_Own = MoveTemp(M_Left);
	M_Left = FClaim();
	M_LeftCopy = FLeftCopy();
}

void FWorldBuilderRecovery::DiscardLeftCopy()
{
	if (M_Left.GetIsHeld())
	{
		DeleteCopy(M_Left);
		Release(M_Left);
	}
	M_LeftCopy = FLeftCopy();
}
