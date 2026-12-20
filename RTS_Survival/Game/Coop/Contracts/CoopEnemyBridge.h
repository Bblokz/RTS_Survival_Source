#pragma once

#include "CoreMinimal.h"

class AActor;
struct FRTSMatchStart;

namespace CoopBindings
{
	/** @brief Keep host presentation working across channel loss without granting local identities to guests.
	 * @param Start Current match, if still installed.
	 * @param Address Packed marker or film subject from the mission journal.
	 * @return The current subject, or null when the viewer cannot resolve it.
	 */
	AActor* ResolveSubject(const FRTSMatchStart* Start, uint64 Address);
}
