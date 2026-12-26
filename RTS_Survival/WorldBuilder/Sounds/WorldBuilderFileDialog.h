// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"

/** The window of Windows in which a player chooses files. */
namespace WorldBuilderFileDialog
{
	/**
	 * @brief Stands still until the player has chosen; the game does not go on in the meantime. Opens where the player last chose files.
	 * @return Empty when the player closes it.
	 */
	TArray<FString> ChooseSounds();
}
