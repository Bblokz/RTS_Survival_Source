// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "WorldBuilderDocument.h"

/** A saved map as the lists show it. */
struct FWorldBuilderMapFile
{
	FString FilePath;
	FWorldBuilderMapHeader Header;
};

/**
 * @brief The player's custom maps on disk: one .rwbmap file per map in Saved/CustomMaps. Players share a map by copying
 * its file, so the map id inside the file identifies a map and the file name does not.
 */
namespace WorldBuilderMapLibrary
{
	FString GetFolder();

	/** @return All readable files, the last saved one first; there can be more of one map. Damaged files are logged and left out. */
	TArray<FWorldBuilderMapFile> ListFiles();
	/** @return All maps, the last saved one first; of each map only the file that was saved last. */
	TArray<FWorldBuilderMapFile> ListMaps();

	/**
	 * @brief Saves a map over the file that it came from, or in a new file named after the map. Other files of the same map stay.
	 * @param Document Map to save; its saved time is set.
	 * @param OutError Why saving failed, for the player.
	 * @return Whether the complete file is on disk; a failed save leaves the earlier file as it was.
	 */
	bool Save(FWorldBuilderDocument& Document, FText& OutError);
	TSharedPtr<FWorldBuilderDocument> Load(const FString& FilePath, FText& OutError);
	TSharedPtr<FWorldBuilderDocument> LoadById(const FGuid& Id, FText& OutError);
	/** Deletes all files of the map: the list shows them as one, and an older one would take the place of the deleted. */
	bool Delete(const FGuid& Id);

	/**
	 * @brief Writes a new file first and then puts it in the place of the old one. Any thread may call it.
	 * @return Whether the complete file is on disk; if not, the earlier file is as it was.
	 */
	bool WriteFile(const FString& FilePath, const TArray<uint8>& Bytes);
	/** Brings back a file whose replacement was cut off, and clears away what that left behind. */
	void RepairFile(const FString& FilePath);
}
