// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

class UGameInstance;

/**
 * @brief Watches the picture under the tactical map from outside; -WarsawMapPicture=<name> starts it.
 * Logs at each capture time what was still loading, saves the picture whenever it has changed, and takes a
 * second one much later to compare. Changes nothing in the capture itself. Log lines: RTS_WARSAW map_picture.
 */
namespace WarsawMapPicture
{
	void Start(UGameInstance& Instance);
	void Stop();
}
