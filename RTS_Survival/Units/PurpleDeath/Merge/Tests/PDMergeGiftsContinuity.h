#pragma once

#include "CoreMinimal.h"

class AActor;

namespace PDMergeGiftsTests
{
	/** @brief Checks whether the map test's gift submit interrupts the host's native action.
	 * @param Host Ram or Quill Walker used in the map test.
	 * @param Submit Synchronous gift submission, invoked once.
	 * @return Whether submission succeeded and the sampled native state stayed the same.
	 */
	bool CheckContinuity(AActor& Host, TFunctionRef<bool()> Submit);
}
