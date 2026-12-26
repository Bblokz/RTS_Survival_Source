// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "Async/Future.h"
#include "CoreMinimal.h"
#include "GenericPlatform/GenericPlatformFile.h"

struct FWorldBuilderDocument;

/**
 * @brief The recovery copy of the map that this game is building: a file beside the maps that only stays when the game
 * crashes or is killed. A copy is a whole map file under another extension, in a folder that no list of maps reads. Its
 * header tells which map it belongs to; without a saved time that map was never saved.
 *
 * Every game has files of its own. It keeps a lock file open for as long as it runs, so that a second game on the same PC
 * leaves its copy alone, and Windows lets go of the lock when a game dies.
 */
class FWorldBuilderRecovery
{
public:
	/** A copy that a dead game left; no other game can take it as long as this game knows it. */
	struct FLeftCopy
	{
		TSharedPtr<FWorldBuilderDocument> Document;
		// In UTC.
		FDateTime WrittenAt = FDateTime(0);
	};

	explicit FWorldBuilderRecovery(const FString& Folder);
	~FWorldBuilderRecovery();
	UE_NONCOPYABLE(FWorldBuilderRecovery)

	/** @return Where the copies of the player's maps go. */
	static FString GetDefaultFolder();

	/**
	 * @brief Writes a map over this game's copy, on another thread.
	 * @param Document The map as it is now; the caller hands it over.
	 */
	void Write(FWorldBuilderDocument&& Document);
	bool GetIsWriting() const;
	/** @return Whether the last copy could not be written, for example on a full disk, so that it has to be tried again. */
	bool GetHasFailed() const;
	/** Waits until the copy is on disk. */
	void FinishWriting();
	/** Deletes this game's copy: the map is saved, or the player does not want the changes. */
	void Remove();
	/** Leaves this game's copy on disk for a later time, as if the game had died. */
	void Abandon();
	/** @return Where this game writes its copy. */
	FString GetFilePath() const;

	/** @return The newest copy of a game that no longer runs, or null. Damaged ones are deleted. */
	const FLeftCopy* FindLeftCopy();
	/** @return The copy that was found last, or null. */
	const FLeftCopy* GetLeftCopy() const { return M_Left.GetIsHeld() ? &M_LeftCopy : nullptr; }
	/** Makes the found copy that of this game, once the map in it is open; a crash after that still finds it. */
	void AdoptLeftCopy();
	void DiscardLeftCopy();

private:
	struct FClaim
	{
		FString Name;
		TUniquePtr<IFileHandle> Lock;

		bool GetIsHeld() const { return Lock.IsValid(); }
	};

	FString MakePath(const FString& Name, const TCHAR* Extension) const;
	/** @return Whether the lock of these files is ours now; not while another game holds it. */
	bool Claim(const FString& Name, FClaim& OutClaim) const;
	/** Lets go of the files and deletes the lock file. */
	void Release(FClaim& Claim) const;
	void DeleteCopy(const FClaim& Claim) const;
	/** Clears up what a cut off write left. @return Whether the copy can be opened. */
	bool ReadCopy(const FClaim& Claim, FLeftCopy& OutCopy) const;
	TArray<FString> ListNames() const;

	FString M_Folder;
	FClaim M_Own;
	FClaim M_Left;
	FLeftCopy M_LeftCopy;
	// Whether the copy is on disk.
	TFuture<bool> M_Writing;
	bool bM_HasFailed = false;
};
