// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderMapLibrary.h"

#include "HAL/FileManager.h"
#include "HAL/PlatformFileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"

#define LOCTEXT_NAMESPACE "WorldBuilderMapLibrary"

DEFINE_LOG_CATEGORY_STATIC(LogWorldBuilderMaps, Log, All);

namespace WorldBuilderMapLibraryPrivate
{
	const TCHAR* const Extension = TEXT(".rwbmap");
	const TCHAR* const TemporaryExtension = TEXT(".tmp");
	const TCHAR* const BackupExtension = TEXT(".bak");
	constexpr int64 MaxFileBytes = 80ll * 1024 * 1024;

	bool ReadFile(const FString& FilePath, TArray<uint8>& OutBytes)
	{
		const int64 Size = IFileManager::Get().FileSize(*FilePath);
		return Size > 0 && Size <= MaxFileBytes && FFileHelper::LoadFileToArray(OutBytes, *FilePath);
	}

	FString FindFile(const FGuid& Id)
	{
		for (const FWorldBuilderMapFile& Map : WorldBuilderMapLibrary::ListMaps())
		{
			if (Map.Header.Id == Id)
			{
				return Map.FilePath;
			}
		}
		return FString();
	}

	/**
	 * @return The file that this map was opened from or saved to, if it still holds that version. Any other can be of a friend or of a
	 * second game, also under the same name. A map that knows no file, such as a recovery copy, takes the one with its version.
	 */
	FString FindOwnFile(const FWorldBuilderDocument& Document, const TArray<FWorldBuilderMapFile>& Files)
	{
		const FWorldBuilderMapFile* const Own = Files.FindByPredicate([&Document](const FWorldBuilderMapFile& File)
		{
			const bool bIsAtPlace = Document.FilePath.IsEmpty() || FPaths::IsSamePath(File.FilePath, Document.FilePath);
			return bIsAtPlace && File.Header.Id == Document.Header.Id && File.Header.SavedAt == Document.Header.SavedAt;
		});
		if (Own || Document.FilePath.IsEmpty())
		{
			return Own ? Own->FilePath : FString();
		}
		const bool bIsKnown = Files.ContainsByPredicate([&Document](const FWorldBuilderMapFile& File)
		{
			return FPaths::IsSamePath(File.FilePath, Document.FilePath);
		});
		// One that another program holds cannot be read now, and is no reason to begin a second file.
		TArray<uint8> Bytes;
		const bool bIsHeld = not bIsKnown && IFileManager::Get().FileExists(*Document.FilePath) && not ReadFile(Document.FilePath, Bytes);
		return bIsHeld ? Document.FilePath : FString();
	}

	/** @return The time of a save: now, but always after the other files of the map, or a friend with a fast clock would have the last one. */
	FDateTime GetTimeOfSave(const FGuid& Id, const TArray<FWorldBuilderMapFile>& Files)
	{
		int64 Ticks = FDateTime::UtcNow().GetTicks();
		for (const FWorldBuilderMapFile& File : Files)
		{
			const int64 Theirs = File.Header.Id == Id ? File.Header.SavedAt.GetTicks() : 0;
			Ticks = FMath::Max(Ticks, FMath::Min(Theirs, FDateTime::MaxValue().GetTicks() - 1) + 1);
		}
		return FDateTime(Ticks);
	}

	/** Names can hold characters that Windows refuses, or be a reserved name such as CON; the id part prevents both. */
	FString MakeFilePath(const FWorldBuilderMapHeader& Header, const FString& OwnPath)
	{
		FString CleanName;
		for (const TCHAR Character : Header.Name)
		{
			const bool bIsPlain = FChar::IsAlnum(Character) && Character < 128;
			CleanName.AppendChar(bIsPlain ? Character : TEXT('_'));
		}
		const FString Id = Header.Id.ToString(EGuidFormats::Digits);
		FString FilePath = WorldBuilderMapLibrary::GetFolder() / FString::Printf(TEXT("%s_%s%s"), *CleanName, *Id, Extension);
		// A player can give any file any name, so another map may already be there, or this map as a friend has changed it.
		while (IFileManager::Get().FileExists(*FilePath) && not FPaths::IsSamePath(FilePath, OwnPath))
		{
			FilePath = FPaths::GetPath(FilePath) / FPaths::GetBaseFilename(FilePath) + TEXT("_") + Extension;
		}
		return FilePath;
	}

	/** Moves a file over another one. A scanner that looks at it is soon done; the game does not stand still for longer than that. */
	bool PutInPlace(const FString& NewPath, const FString& OldPath)
	{
		constexpr int32 Tries = 4;
		constexpr float SecondsBetween = 0.1f;
		constexpr bool bReplaces = true;
		constexpr bool bAlsoReadOnly = false;
		constexpr bool bKeepsAttributes = false;
		constexpr bool bGivesUpAtOnce = true;
		for (int32 Try = 0; Try < Tries; ++Try)
		{
			FPlatformProcess::Sleep(Try > 0 ? SecondsBetween : 0.f);
			if (IFileManager::Get().Move(*NewPath, *OldPath, bReplaces, bAlsoReadOnly, bKeepsAttributes, bGivesUpAtOnce))
			{
				return true;
			}
		}
		return false;
	}

	/** Writes a file and waits until the disk has all of it: after a power cut it would otherwise be there with nothing but zeros. */
	bool WriteToDisk(const FString& FilePath, const TArray<uint8>& Bytes)
	{
		constexpr bool bReachesDisk = true;
		const TUniquePtr<IFileHandle> File(FPlatformFileManager::Get().GetPlatformFile().OpenWrite(*FilePath));
		return File.IsValid() && File->Write(Bytes.GetData(), Bytes.Num()) && File->Flush(bReachesDisk);
	}

	/** Puts the new file in place of the old one; the old one is set aside until that has worked. */
	bool ReplaceFile(const FString& FilePath, const FString& NewFilePath)
	{
		IFileManager& Files = IFileManager::Get();
		const FString BackupPath = FilePath + BackupExtension;
		const bool bHasOld = Files.FileExists(*FilePath);
		if (bHasOld && not PutInPlace(BackupPath, FilePath))
		{
			return false;
		}
		if (not PutInPlace(FilePath, NewFilePath))
		{
			if (bHasOld)
			{
				PutInPlace(FilePath, BackupPath);
			}
			return false;
		}
		Files.Delete(*BackupPath, false, true, true);
		return true;
	}

	/** @return Whether it is a whole map, or one that only a newer game can judge. */
	bool GetIsGoodMap(const TArray<uint8>& Bytes)
	{
		return FWorldBuilderDocument::GetIsWhole(Bytes) || FWorldBuilderDocument::GetMayBeOfNewerGame(Bytes);
	}

	/** Brings back the earlier version of a file whose replacement was cut off, and otherwise clears that version away. */
	void SettleBackup(const FString& FilePath, const TFunctionRef<bool(const TArray<uint8>&)> GetIsGood)
	{
		IFileManager& Files = IFileManager::Get();
		const FString BackupPath = FilePath + BackupExtension;
		if (not Files.FileExists(*BackupPath))
		{
			return;
		}
		if (not Files.FileExists(*FilePath))
		{
			PutInPlace(FilePath, BackupPath);
			return;
		}
		TArray<uint8> Bytes;
		TArray<uint8> Earlier;
		const bool bIsRead = ReadFile(FilePath, Bytes);
		if (bIsRead && GetIsGood(Bytes))
		{
			Files.Delete(*BackupPath, false, true, true);
			return;
		}
		// Another program can hold the file for a moment, and then nothing is wrong with it.
		const bool bIsBad = bIsRead || Files.FileSize(*FilePath) == 0;
		if (bIsBad && ReadFile(BackupPath, Earlier) && GetIsGood(Earlier))
		{
			PutInPlace(FilePath, BackupPath);
		}
	}

	/** Brings back maps whose replacement was cut off, for example by a power cut. */
	void RestoreBackups()
	{
		TArray<FString> Backups;
		const FString Pattern = FString(TEXT("*")) + Extension + BackupExtension;
		IFileManager::Get().FindFiles(Backups, *(WorldBuilderMapLibrary::GetFolder() / Pattern), true, false);
		for (const FString& Backup : Backups)
		{
			const FString BackupPath = WorldBuilderMapLibrary::GetFolder() / Backup;
			SettleBackup(BackupPath.LeftChop(FCString::Strlen(BackupExtension)), GetIsGoodMap);
		}
	}

	/** What the head of a file said when it was read, and how to see that the file has changed since. */
	struct FKnownFile
	{
		FDateTime ChangedAt;
		int64 Size = 0;
		// False when another program held it, so that the next look has to try again.
		bool bIsRead = false;
		bool bIsReadable = false;
		bool bIsWhole = false;
		FWorldBuilderMapHeader Header;
	};

	/** The files of the last look. The lobby asks on every redraw, so a file is only read again after it changed. */
	TMap<FString, FKnownFile>& GetKnownFiles()
	{
		static TMap<FString, FKnownFile> KnownFiles;
		return KnownFiles;
	}

	FKnownFile ReadKnownFile(const FString& FilePath, const FFileStatData& Facts)
	{
		FKnownFile Known;
		Known.ChangedAt = Facts.ModificationTime;
		Known.Size = Facts.FileSize;
		TArray<uint8> Bytes;
		Known.bIsRead = ReadFile(FilePath, Bytes) || Facts.FileSize <= 0 || Facts.FileSize > MaxFileBytes;
		Known.bIsReadable = FWorldBuilderDocument::ReadHeader(Bytes, Known.Header);
		Known.bIsWhole = Known.bIsReadable && FWorldBuilderDocument::GetIsWhole(Bytes);
		if (not Known.bIsReadable)
		{
			UE_LOG(LogWorldBuilderMaps, Warning, TEXT("skipped unreadable map file %s"), *FilePath);
		}
		return Known;
	}

	/** Maps from before units had owners: a building was the enemy's, unless an objective asked to protect it. */
	void FitOwners(FWorldBuilderDocument& Document)
	{
		const UWorldBuilderCatalog* const Catalog = UWorldBuilderCatalog::Get();
		for (FWorldBuilderObject& Object : Document.Objects)
		{
			const FWorldBuilderCatalogEntry* const Entry = IsValid(Catalog) ? Catalog->FindEntry(Object.CatalogId) : nullptr;
			const bool bIsUnit = Entry && Entry->GetPalette() == EWorldBuilderPalette::Units;
			const EWorldBuilderOwner OldOwner = Document.Mission.GetIsProtected(Object.Key) ? EWorldBuilderOwner::Player1
			                                                                                : EWorldBuilderOwner::Enemy;
			const EWorldBuilderOwner Owner = Object.Owner == EWorldBuilderOwner::None ? OldOwner : Object.Owner;
			// Not fitted to the kind of map: that would forget the owner for when the kind is changed back.
			Object.Owner = bIsUnit ? Owner : EWorldBuilderOwner::None;
		}
	}

	/** Objects of a newer game version cannot be shown or played, so they are left out and counted. */
	void DropUnknownObjects(FWorldBuilderDocument& Document)
	{
		const UWorldBuilderCatalog* const Catalog = UWorldBuilderCatalog::Get();
		if (not IsValid(Catalog))
		{
			return;
		}
		Document.UnknownObjects = Document.Objects.RemoveAll([Catalog](const FWorldBuilderObject& Object)
		{
			return Catalog->FindEntry(Object.CatalogId) == nullptr;
		});
		const bool bIsGermanEnemy = WorldBuilderEnemyFactions::GetIsGerman(Document.Mission.EnemyAI.Faction);
		for (FWorldBuilderGroup& Group : Document.Mission.Groups)
		{
			const bool bIsGerman = Group.GetIsOwn() || bIsGermanEnemy;
			Document.UnknownObjects += Group.Units.RemoveAll([Catalog, bIsGerman](const FWorldBuilderUnits& Kind)
			{
				const FWorldBuilderUnitEntry* const Unit = Catalog->FindUnit(Kind.UnitId);
				return not Unit || Unit->bIsForPlayer != bIsGerman;
			});
		}
	}
}

FString WorldBuilderMapLibrary::GetFolder()
{
	return FPaths::ProjectSavedDir() / TEXT("CustomMaps");
}

bool WorldBuilderMapLibrary::WriteFile(const FString& FilePath, const TArray<uint8>& Bytes)
{
	using namespace WorldBuilderMapLibraryPrivate;
	const FString TemporaryPath = FilePath + TemporaryExtension;
	// Written beside the real file first, so a full disk or a crash never costs the player the earlier version.
	IFileManager& Files = IFileManager::Get();
	const bool bIsWritten = not Bytes.IsEmpty() && Files.MakeDirectory(*FPaths::GetPath(FilePath), true)
		&& WriteToDisk(TemporaryPath, Bytes)
		&& ReplaceFile(FilePath, TemporaryPath);
	if (not bIsWritten)
	{
		Files.Delete(*TemporaryPath, false, true, true);
	}
	return bIsWritten;
}

void WorldBuilderMapLibrary::RepairFile(const FString& FilePath, const TFunctionRef<bool(const TArray<uint8>& Bytes)> GetIsGood)
{
	using namespace WorldBuilderMapLibraryPrivate;
	SettleBackup(FilePath, GetIsGood);
	IFileManager::Get().Delete(*(FilePath + TemporaryExtension), false, true, true);
}

void WorldBuilderMapLibrary::RepairMapFile(const FString& FilePath)
{
	RepairFile(FilePath, WorldBuilderMapLibraryPrivate::GetIsGoodMap);
}

bool WorldBuilderMapLibrary::DeleteWithLeftovers(const FString& FilePath)
{
	using namespace WorldBuilderMapLibraryPrivate;
	constexpr bool bMustExist = false;
	constexpr bool bAlsoReadOnly = true;
	constexpr bool bIsQuiet = true;
	IFileManager& Files = IFileManager::Get();
	// First, because it would come back in the place of the file.
	return Files.Delete(*(FilePath + BackupExtension), bMustExist, bAlsoReadOnly, bIsQuiet)
		&& Files.Delete(*(FilePath + TemporaryExtension), bMustExist, bAlsoReadOnly, bIsQuiet)
		&& Files.Delete(*FilePath, bMustExist, bAlsoReadOnly, bIsQuiet);
}

TArray<FWorldBuilderMapFile> WorldBuilderMapLibrary::ListFiles()
{
	using namespace WorldBuilderMapLibraryPrivate;
	// Map files refer to the catalog by name, and only names that are loaded are recognised.
	UWorldBuilderCatalog::Get();
	RestoreBackups();
	TArray<FString> FileNames;
	IFileManager::Get().FindFiles(FileNames, *(GetFolder() / (FString(TEXT("*")) + Extension)), true, false);
	TMap<FString, FKnownFile>& KnownFiles = GetKnownFiles();
	TMap<FString, FKnownFile> FilesNow;
	TArray<FWorldBuilderMapFile> Maps;
	for (const FString& FileName : FileNames)
	{
		const FString FilePath = GetFolder() / FileName;
		const FFileStatData Facts = IFileManager::Get().GetStatData(*FilePath);
		const FKnownFile* const Earlier = KnownFiles.Find(FilePath);
		const bool bIsSame = Earlier && Earlier->bIsRead && Earlier->ChangedAt == Facts.ModificationTime && Earlier->Size == Facts.FileSize;
		const FKnownFile& Known = FilesNow.Add(FilePath, bIsSame ? *Earlier : ReadKnownFile(FilePath, Facts));
		if (Known.bIsReadable)
		{
			Maps.Add({FilePath, Known.Header, Known.bIsWhole});
		}
	}
	KnownFiles = MoveTemp(FilesNow);
	Maps.Sort([](const FWorldBuilderMapFile& A, const FWorldBuilderMapFile& B)
	{
		return A.Header.SavedAt > B.Header.SavedAt;
	});
	return Maps;
}

int32 WorldBuilderMapLibrary::CountUnreadable()
{
	int32 Count = 0;
	for (const TPair<FString, WorldBuilderMapLibraryPrivate::FKnownFile>& Each : WorldBuilderMapLibraryPrivate::GetKnownFiles())
	{
		Count += Each.Value.bIsReadable ? 0 : 1;
	}
	return Count;
}

TArray<FWorldBuilderMapFile> WorldBuilderMapLibrary::ListMaps()
{
	TArray<FWorldBuilderMapFile> Maps = ListFiles();
	// A damaged copy never hides a good one.
	TSet<FGuid> WholeIds;
	for (const FWorldBuilderMapFile& Map : Maps)
	{
		if (Map.bIsWhole)
		{
			WholeIds.Add(Map.Header.Id);
		}
	}
	Maps.RemoveAll([&WholeIds](const FWorldBuilderMapFile& Map) { return not Map.bIsWhole && WholeIds.Contains(Map.Header.Id); });
	// A copied file has the same id as its original: only the newest counts.
	TSet<FGuid> SeenIds;
	Maps.RemoveAll([&SeenIds](const FWorldBuilderMapFile& Map)
	{
		bool bIsAlreadySeen = false;
		SeenIds.Add(Map.Header.Id, &bIsAlreadySeen);
		return bIsAlreadySeen;
	});
	return Maps;
}

bool WorldBuilderMapLibrary::Save(FWorldBuilderDocument& Document, FText& OutError)
{
	using namespace WorldBuilderMapLibraryPrivate;
	const FDateTime SavedBefore = Document.Header.SavedAt;
	// Another file of the same map can be what a friend has sent: that one stays.
	const TArray<FWorldBuilderMapFile> Files = ListFiles();
	const FString OldPath = FindOwnFile(Document, Files);
	Document.Header.SavedAt = GetTimeOfSave(Document.Header.Id, Files);
	const FString NewPath = MakeFilePath(Document.Header, OldPath);
	const TArray<uint8> Bytes = Document.ToBytes();
	if (Bytes.IsEmpty())
	{
		Document.Header.SavedAt = SavedBefore;
		OutError = LOCTEXT("TooLarge", "The map is too large to save. Delete some objects, roads or triggers, or shorten texts in triggers.");
		return false;
	}
	if (not WriteFile(NewPath, Bytes))
	{
		Document.Header.SavedAt = SavedBefore;
		OutError = FText::Format(LOCTEXT("SaveFailed", "The map could not be written to {0}."),
		                         FText::FromString(FPaths::ConvertRelativePathToFull(GetFolder())));
		return false;
	}
	const bool bIsRenamed = not OldPath.IsEmpty() && not FPaths::IsSamePath(OldPath, NewPath);
	if (bIsRenamed)
	{
		DeleteWithLeftovers(OldPath);
	}
	Document.FilePath = NewPath;
	UE_LOG(LogWorldBuilderMaps, Display, TEXT("saved map %s"), *NewPath);
	return true;
}

TSharedPtr<FWorldBuilderDocument> WorldBuilderMapLibrary::Load(const FString& FilePath, FText& OutError)
{
	TArray<uint8> Bytes;
	if (not WorldBuilderMapLibraryPrivate::ReadFile(FilePath, Bytes))
	{
		OutError = LOCTEXT("ReadFailed", "The map file could not be read.");
		return nullptr;
	}
	UWorldBuilderCatalog::Get();
	const TSharedPtr<FWorldBuilderDocument> Document = FWorldBuilderDocument::FromBytes(Bytes, OutError);
	if (Document.IsValid())
	{
		WorldBuilderMapLibraryPrivate::DropUnknownObjects(*Document);
		WorldBuilderMapLibraryPrivate::FitOwners(*Document);
		// A copy of the recovery stands in another folder; saving must not count that as the file of the map.
		const bool bIsOfLibrary = FPaths::IsSamePath(FPaths::GetPath(FilePath), GetFolder());
		Document->FilePath = bIsOfLibrary ? FilePath : FString();
	}
	return Document;
}

TSharedPtr<FWorldBuilderDocument> WorldBuilderMapLibrary::LoadById(const FGuid& Id, FText& OutError)
{
	const FString FilePath = WorldBuilderMapLibraryPrivate::FindFile(Id);
	if (FilePath.IsEmpty())
	{
		OutError = LOCTEXT("MapGone", "This map no longer exists.");
		return nullptr;
	}
	return Load(FilePath, OutError);
}

bool WorldBuilderMapLibrary::Delete(const FGuid& Id)
{
	bool bIsDeleted = false;
	bool bIsLeft = false;
	for (const FWorldBuilderMapFile& File : ListFiles())
	{
		if (File.Header.Id == Id)
		{
			const bool bIsGone = DeleteWithLeftovers(File.FilePath);
			bIsDeleted |= bIsGone;
			bIsLeft |= not bIsGone;
		}
	}
	return bIsDeleted && not bIsLeft;
}

#undef LOCTEXT_NAMESPACE
