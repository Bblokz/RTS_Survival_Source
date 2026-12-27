// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderCameraViews.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderTriggerClipboard.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderTriggerLog.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderPaintMemory.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "WorldBuilderDocument.h"
#include "WorldBuilderRecovery.h"

#include "WorldBuilderSession.generated.h"

class UWorldBuilderCatalog;

/**
 * @brief Holds the map that is being built while levels change: the main menu opens the builder through it, the builder
 * changes landscapes through it (which reloads the level) and comes back to it after a test match.
 */
UCLASS()
class UWorldBuilderSession : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	static UWorldBuilderSession* Get(const UObject* WorldContextObject);

	/** @return Whether a test drives this game; it must not touch the player's own files. */
	static bool GetIsAutomaticTest();

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	/** A normal end of the game: the recovery copy is only for the others. */
	virtual void Deinitialize() override;

	/** The WORLD BUILDER button of the start menu: opens the last map, or a new one the first time. */
	UFUNCTION(BlueprintCallable, Category = "World Builder", meta = (WorldContext = "WorldContextObject"))
	static void OpenWorldBuilder(const UObject* WorldContextObject);

	/**
	 * @brief Loads the template level of the map's landscape and edits the map there.
	 * @param Document Map to edit; it becomes the session's map.
	 * @return False (and nothing happens) when the map's landscape is not in the catalog.
	 */
	bool OpenBuilder(const TSharedRef<FWorldBuilderDocument>& Document);

	/** Forgets the map and its unsaved changes; the builder opens the last saved map next time. */
	void DropDocument();

	/** Leaves the builder; the map stays in memory unless it was dropped, so reopening the builder continues it. */
	void ReturnToMainMenu() const;

	const TSharedPtr<FWorldBuilderDocument>& GetDocument() const { return M_Document; }

	/** @return The session's map, or a new one for the running template level when the level was opened directly. */
	TSharedRef<FWorldBuilderDocument> GetOrMakeDocument(const UWorld& World, const UWorldBuilderCatalog& Catalog);

	void SetHasUnsavedChanges(const bool bHasUnsavedChanges) { bM_HasUnsavedChanges = bHasUnsavedChanges; }
	bool GetHasUnsavedChanges() const { return bM_HasUnsavedChanges; }
	/** The changes are saved or the player gave them up, so there is nothing left to recover. */
	void SettleChanges();

	/** @return The recovery copy of this game; null in automatic tests, which must leave those of the player alone. */
	FWorldBuilderRecovery* GetRecovery();
	/** For the automatic test: copies go to and come from this folder from now on; an empty one makes no more copies. */
	void UseRecoveryFolder(const FString& Folder);
	/** @return Once true after the builder was opened from the menu: it then offers what a crash left behind. */
	bool TakeOffersRecovery();
	/** Opens the copy that FindLeftCopy found, as unsaved changes of its map. @return False when its landscape is unknown. */
	bool OpenLeftCopy();

	/** How the player last looked at a map; the level changes for a test match, and then the map opens again. */
	void SetKeptView(const FWorldBuilderKeptView& View) { M_KeptView = View; }
	const FWorldBuilderKeptView& GetKeptView() const { return M_KeptView; }

	/** The paint of the landscapes that the open map had before. */
	FWorldBuilderPaintMemory& GetPaintMemory() { return M_PaintMemory; }

	/** What was copied on the trigger screen. */
	const TSharedRef<FWorldBuilderTriggerClipboard>& GetTriggerClipboard() const { return M_TriggerClipboard; }
	/** The match that the player starts from the builder, and what its triggers did. */
	FWorldBuilderTestMatch& GetTestMatch() { return M_TestMatch; }
	const FWorldBuilderTestMatch& GetTestMatch() const { return M_TestMatch; }

	/** @return Once true, when the builder opened on an empty map because the player has none: it then asks what to make. */
	bool TakeIsFirstMap();

private:
	void OnLevelOpened(UWorld* World);

	TSharedPtr<FWorldBuilderDocument> M_Document;
	bool bM_HasUnsavedChanges = false;
	bool bM_IsFirstMap = false;
	FWorldBuilderKeptView M_KeptView;
	bool bM_OffersRecovery = false;
	// Made at the first use.
	TUniquePtr<FWorldBuilderRecovery> M_Recovery;
	TSharedRef<FWorldBuilderTriggerClipboard> M_TriggerClipboard = MakeShared<FWorldBuilderTriggerClipboard>();
	FWorldBuilderTestMatch M_TestMatch;
	FWorldBuilderPaintMemory M_PaintMemory;
	FDelegateHandle M_LevelOpenedHandle;
};
