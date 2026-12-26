// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "WorldBuilderDocument.h"

/** A saved map as the lists show it. */
struct FWorldBuilderMapFile
{
	FString FilePath;
	FWorldBuilderMapHeader Header;
	// False when the head can be read and the rest is damaged, as after a copy that was cut off.
	bool bIsWhole = true;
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
	/** @return How many files the last list left out: damaged, in use, or made with a newer version of the game. */
	int32 CountUnreadable();

	/**
	 * @brief Saves a map over the file that it came from, or in a new file named after the map. Other files of the same map stay, also
	 * when one of them has taken the place of the file that the map came from.
	 * @param Document Map to save; its saved time is set, always the latest of all files of the map.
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
	/**
	 * @brief Brings back a file whose replacement was cut off, and clears away what that left behind.
	 * @param GetIsGood Whether a file with these bytes is whole; if not, the version from before takes its place.
	 */
	void RepairFile(const FString& FilePath, TFunctionRef<bool(const TArray<uint8>& Bytes)> GetIsGood);
	/** The same for a file with a map in it. */
	void RepairMapFile(const FString& FilePath);
	/** Deletes a file with what a cut off write has left beside it. @return Whether nothing of it is left. */
	bool DeleteWithLeftovers(const FString& FilePath);
}
