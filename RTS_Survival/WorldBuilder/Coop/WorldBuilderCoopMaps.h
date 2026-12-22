// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"

struct FRTSCoopCustomMap;
struct FWorldBuilderDocument;

/** @brief The player's co-op maps for the co-op lobby, which knows a map only by its id and the digest of its file. */
namespace WorldBuilderCoopMaps
{
	/** Lets the lobby list and check the maps; UWorldBuilderCustomMaps calls this when the game starts. */
	void Register();

	/**
	 * @brief Loads the map of a match that both PCs agreed on.
	 * @param Map The lobby's choice.
	 * @param OutError For the player, when the file is gone or was changed since.
	 */
	TSharedPtr<FWorldBuilderDocument> Load(const FRTSCoopCustomMap& Map, FText& OutError);
}
