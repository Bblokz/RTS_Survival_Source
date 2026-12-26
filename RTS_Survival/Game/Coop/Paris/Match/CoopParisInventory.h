// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"

namespace CoopParisInventory
{
	/**
	 * @brief Lists every class the match spawns after its start. The net layer loads and numbers them on both PCs before
	 * the match begins; a class that is missing here cannot be sent to the guest later.
	 */
	TArray<FString> ListClasses();
}
