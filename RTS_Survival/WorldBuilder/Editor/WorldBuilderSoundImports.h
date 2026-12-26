// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/WorldBuilder/Sounds/WorldBuilderSoundChange.h"

class FWorldBuilderMissionEditor;
struct FWorldBuilderDocument;

/** A line that still needs a place in the map, or could not go into it. */
struct FWorldBuilderSoundImportLine
{
	int64 Key = 0;
	FString Name;
	EWorldBuilderFilmTrack Track = EWorldBuilderFilmTrack::Sound;
	FText Error;
};

/** What changed since the last update, for the cutting room. */
struct FWorldBuilderSoundImportsUpdate
{
	FString SelectedId;
	TArray<FText> Messages;
	bool bLinesChanged = false;
};

/**
 * @brief Keeps imports with the builder while its cutting room is closed. Work goes into the map in the order the player
 * chose it, and each drop is one edit.
 */
class FWorldBuilderSoundImports
{
public:
	/** @return Whether the map changed and the old lines were dropped. */
	bool SetDocument(const FWorldBuilderDocument& Document);

	/**
	 * @brief Keeps the target of a drop even while the player works on another film.
	 * @param Paths Chosen files and folders.
	 * @param Track The row under the drop, or unset to guess each file's row.
	 * @param PiecesAt The time that the drop snapped to, or unset to import sounds alone.
	 * @param Film The film that was open at the drop.
	 * @return A message when no files could be queued.
	 */
	FText Add(const TArray<FString>& Paths, const TOptional<EWorldBuilderFilmTrack>& Track, const TOptional<float>& PiecesAt, int32 Film);
	/**
	 * @brief Advances the queue without disturbing the current edit.
	 * @param Document The map currently open.
	 * @param Editor The editor bound to that map.
	 * @param bCanCommit False while the player is still editing something.
	 * @return Changes for the list and messages for the player.
	 */
	FWorldBuilderSoundImportsUpdate Update(const FWorldBuilderDocument& Document, FWorldBuilderMissionEditor& Editor, bool bCanCommit = true);
	bool GetIsImporting() const { return not M_Batches.IsEmpty(); }
	TArray<FWorldBuilderSoundImportLine> GetLines() const;
	bool DismissFailure(int64 Key);
	FText GetLatestFailureMessage() const;
	TOptional<FWorldBuilderSoundOrigin> FindOrigin(const FString& Id) const;
	void KeepOrigin(const FString& Id, const FWorldBuilderSoundOrigin& Origin);

private:
	struct FBatch
	{
		FWorldBuilderSoundImport Import;
		TOptional<float> PiecesAt;
		TOptional<EWorldBuilderFilmTrack> Track;
		int32 Film = 0;
		// The importer numbers its own files. The list also needs stable keys across batches.
		int64 FirstLine = 0;
		TSet<int32> ReportedFailures;
	};

	void CollectFailures(FBatch& Batch, FWorldBuilderSoundImportsUpdate& Result);
	void Commit(FBatch& Batch, FWorldBuilderMissionEditor& Editor, FWorldBuilderSoundImportsUpdate& Result);
	void KeepCommittedFiles(const FBatch& Batch, const FWorldBuilderMission& Mission, FWorldBuilderSoundImportsUpdate& Result);
	void AddFailure(FWorldBuilderSoundImportLine Line, const FText& Error, FWorldBuilderSoundImportsUpdate& Result);

	// Used only for identity. Undo edits the same document, and reloading can reuse its header id.
	const FWorldBuilderDocument* M_Document = nullptr;
	FGuid M_DocumentId;
	TArray<TUniquePtr<FBatch>> M_Batches;
	TArray<FWorldBuilderSoundImportLine> M_Failures;
	TMap<FString, FWorldBuilderSoundOrigin> M_Origins;
	int64 M_NextLine = 1;
};
