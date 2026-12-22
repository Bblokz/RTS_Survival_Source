// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "WorldBuilderDocument.h"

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

	/** @return Once true, when the builder opened on an empty map because the player has none: it then asks what to make. */
	bool TakeIsFirstMap();

private:
	TSharedPtr<FWorldBuilderDocument> M_Document;
	bool bM_HasUnsavedChanges = false;
	bool bM_IsFirstMap = false;
};
