#pragma once

#include "CoreMinimal.h"

struct FOwnerValue;

/**
 * @brief The aggro stance and target preference of the client's own units.
 * Both are settings of the unit on the host; the client's copy keeps the same values, so the buttons of the unit
 * info panel show what the unit really does. They travel in free numbers of the unit's Choice row.
 */
struct FRTSOwnerModes
{
	/** @brief Host: writes the unit's stance and preference into its row. */
	static void Capture(AActor& Unit, FOwnerValue& Row);

	/** @return Whether the client's copy got another stance or preference than it had. */
	static bool Install(AActor& Unit, const FOwnerValue& Row);
};
