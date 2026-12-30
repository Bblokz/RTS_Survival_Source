#pragma once

#include "RTS_Survival/Units/PurpleDeath/Merge/Gifts/PDMergeGiftHit.h"

namespace PDMergeGifts
{
	EPDMergeResult CheckPlacement(const AActor& Host, int32 Owner, const FPDGiftCast& Cast,
	                              const FPDMergeSettings* Limits = nullptr);
	bool CanPlaceAt(const AActor& Host, int32 Owner, const FPDGiftCast& Cast);

	TArray<FGiftCandidate> FindFanCandidates(const AActor& Host, int32 Owner, const FPDGiftCast& Cast,
	                                        const FPDMergeSettings& Settings);

	/** @brief Takes a local wire sample, including tracked soldiers that left the search box this step.
	 * @param Host Field owner to ignore in the spatial query.
	 * @param Owner Player whose hostile channels apply.
	 * @param Cast Frozen wire geometry.
	 * @param Settings Wire dimensions and burst radius.
	 * @param Previous Last local baseline.
	 * @param Now Actual game time of this sample.
	 * @return One position per eligible body.
	 */
	FWireSample SampleWireSoldiers(const AActor& Host, int32 Owner, const FPDGiftCast& Cast,
	                               const FPDMergeSettings& Settings, const FWireSample& Previous, double Now);
}
