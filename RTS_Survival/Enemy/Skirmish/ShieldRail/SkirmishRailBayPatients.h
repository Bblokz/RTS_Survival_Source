// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

class AShieldRailBase;
class UShieldRailHQBaysComponent;

/** The AI of a rail base uses the bays on the plate of its HQ. */
namespace SkirmishRailBayPatients
{
	/**
	 * @brief Sends the most damaged idle vehicle and squad round the HQ into the bay for it, when that bay is free. A bay
	 * itself only takes in who stops right beside it. Units that fight, drive or sit in a building stay where they are.
	 */
	void SendIn(const AShieldRailBase& Base, const UShieldRailHQBaysComponent& Bays);
}
