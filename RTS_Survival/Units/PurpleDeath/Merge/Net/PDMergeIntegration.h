#pragma once

#include "RTS_Survival/Units/PurpleDeath/Merge/PDMerge.h"
#include "UObject/ObjectKey.h"

class UWorld;

namespace PDMerge::Net
{
	// Orders owns the grant. Core asks again at debit while the execution is still live.
	bool CanContinueMerge(const ASquadController& Source, const AActor& Host, uint64 ExecutionSerial,
		TSharedPtr<const FPDMergeOrderGrant>& OutGuestGrant);
	// A receipt alone cannot distinguish the last payment from a combat loss or a hidden pack.
	void PaidRetirement(AActor& Host, FObjectKey SourceKey, const FPDMergeOrderGrant& Grant);

	// Per-viewer state owned by Net. An unbound, hidden or revoked identity fails closed.
	bool IsGuestOriginal(const AActor& Actor);
	bool ReadGuestSource(const ASquadController& Source, FPDMergeSourceSnapshot& OutSnapshot);
	bool ReadGuestRoom(const AActor& Host, int32& OutReservedPoints);
	void SourceChanged(ASquadController& Source);
	void CleanupReplication(const UWorld& World);
}
