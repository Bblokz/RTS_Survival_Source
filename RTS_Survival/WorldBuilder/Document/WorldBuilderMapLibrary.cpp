// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderMapLibrary.h"

#include "HAL/FileManager.h"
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
	 * @return The file that this map was opened from or saved to, if it still holds this map. A map that knows none, such as a
	 * recovery copy, was made from the version that was saved at the same moment; any other can be of a friend.
	 */
	FString FindOwnFile(const FWorldBuilderDocument& Document)
	{
		const TArray<FWorldBuilderMapFile> Files = WorldBuilderMapLibrary::ListFiles();
		const FWorldBuilderMapFile* const Own = Files.FindByPredicate([&Document](const FWorldBuilderMapFile& File)
		{
			const bool bIsOwn = Document.FilePath.IsEmpty() ? File.Header.SavedAt == Document.Header.SavedAt
				: FPaths::IsSamePath(File.FilePath, Document.FilePath);
			return bIsOwn && File.Header.Id == Document.Header.Id;
		});
		return Own ? Own->FilePath : FString();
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

	/** Puts the new file in place of the old one; the old one is set aside until that has worked. */
	bool ReplaceFile(const FString& FilePath, const FString& NewFilePath)
	{
		IFileManager& Files = IFileManager::Get();
		const FString BackupPath = FilePath + BackupExtension;
		const bool bHasOld = Files.FileExists(*FilePath);
		if (bHasOld && not Files.Move(*BackupPath, *FilePath, true))
		{
			return false;
		}
		if (not Files.Move(*FilePath, *NewFilePath, true))
		{
			if (bHasOld)
			{
				Files.Move(*FilePath, *BackupPath, true);
			}
			return false;
		}
		Files.Delete(*BackupPath, false, true, true);
		return true;
	}

	/** Brings back a map whose replacement was cut off, for example by a power cut. */
	void RestoreBackups()
	{
		TArray<FString> Backups;
		const FString Pattern = FString(TEXT("*")) + Extension + BackupExtension;
		IFileManager::Get().FindFiles(Backups, *(WorldBuilderMapLibrary::GetFolder() / Pattern), true, false);
		for (const FString& Backup : Backups)
		{
			const FString BackupPath = WorldBuilderMapLibrary::GetFolder() / Backup;
			const FString FilePath = BackupPath.LeftChop(FCString::Strlen(BackupExtension));
			if (not IFileManager::Get().FileExists(*FilePath))
			{
				IFileManager::Get().Move(*FilePath, *BackupPath, false);
			}
		}
	}

	/** What the head of a file said when it was read, and how to see that the file has changed since. */
	struct FKnownFile
	{
		FDateTime ChangedAt;
		int64 Size = 0;
		bool bIsReadable = false;
		FWorldBuilderMapHeader Header;
	};

	FKnownFile ReadKnownFile(const FString& FilePath, const FFileStatData& Facts)
	{
		FKnownFile Known;
		Known.ChangedAt = Facts.ModificationTime;
		Known.Size = Facts.FileSize;
		TArray<uint8> Bytes;
		Known.bIsReadable = ReadFile(FilePath, Bytes) && FWorldBuilderDocument::ReadHeader(Bytes, Known.Header);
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
		&& FFileHelper::SaveArrayToFile(Bytes, *TemporaryPath)
		&& ReplaceFile(FilePath, TemporaryPath);
	if (not bIsWritten)
	{
		Files.Delete(*TemporaryPath, false, true, true);
	}
	return bIsWritten;
}

void WorldBuilderMapLibrary::RepairFile(const FString& FilePath)
{
	using namespace WorldBuilderMapLibraryPrivate;
	IFileManager& Files = IFileManager::Get();
	const FString BackupPath = FilePath + BackupExtension;
	if (not Files.FileExists(*FilePath) && Files.FileExists(*BackupPath))
	{
		Files.Move(*FilePath, *BackupPath, false);
	}
	if (Files.FileExists(*FilePath))
	{
		Files.Delete(*BackupPath, false, true, true);
	}
	Files.Delete(*(FilePath + TemporaryExtension), false, true, true);
}

TArray<FWorldBuilderMapFile> WorldBuilderMapLibrary::ListFiles()
{
	using namespace WorldBuilderMapLibraryPrivate;
	// Map files refer to the catalog by name, and only names that are loaded are recognised.
	UWorldBuilderCatalog::Get();
	RestoreBackups();
	TArray<FString> FileNames;
	IFileManager::Get().FindFiles(FileNames, *(GetFolder() / (FString(TEXT("*")) + Extension)), true, false);
	// The lobby asks on every redraw, so a file is only read again after it changed.
	static TMap<FString, FKnownFile> KnownFiles;
	TMap<FString, FKnownFile> FilesNow;
	TArray<FWorldBuilderMapFile> Maps;
	for (const FString& FileName : FileNames)
	{
		const FString FilePath = GetFolder() / FileName;
		const FFileStatData Facts = IFileManager::Get().GetStatData(*FilePath);
		const FKnownFile* const Earlier = KnownFiles.Find(FilePath);
		const bool bIsSame = Earlier && Earlier->ChangedAt == Facts.ModificationTime && Earlier->Size == Facts.FileSize;
		const FKnownFile& Known = FilesNow.Add(FilePath, bIsSame ? *Earlier : ReadKnownFile(FilePath, Facts));
		if (Known.bIsReadable)
		{
			Maps.Add({FilePath, Known.Header});
		}
	}
	KnownFiles = MoveTemp(FilesNow);
	Maps.Sort([](const FWorldBuilderMapFile& A, const FWorldBuilderMapFile& B)
	{
		return A.Header.SavedAt > B.Header.SavedAt;
	});
	return Maps;
}

TArray<FWorldBuilderMapFile> WorldBuilderMapLibrary::ListMaps()
{
	TArray<FWorldBuilderMapFile> Maps = ListFiles();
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
	const FString OldPath = FindOwnFile(Document);
	Document.Header.SavedAt = FDateTime::UtcNow();
	const FString NewPath = MakeFilePath(Document.Header, OldPath);
	const TArray<uint8> Bytes = Document.ToBytes();
	if (Bytes.IsEmpty())
	{
		Document.Header.SavedAt = SavedBefore;
		OutError = LOCTEXT("TooLarge", "The map is too large to save. Shorten texts in triggers, or delete some triggers.");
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
		IFileManager::Get().Delete(*OldPath);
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
			const bool bIsGone = IFileManager::Get().Delete(*File.FilePath);
			bIsDeleted |= bIsGone;
			bIsLeft |= not bIsGone;
		}
	}
	return bIsDeleted && not bIsLeft;
}

#undef LOCTEXT_NAMESPACE
