#pragma once

#include "RTSOwnerWire.h"

/** @brief Retain one immutable transaction until the owning guest acknowledges its exact contents. */
class FRTSOwnerPublisher
{
public:
	/** @brief Bound delta comparison to rows touched since the outgoing frame was frozen.
	 * @param Current Full frame including unchanged rows for repair and proof.
	 * @param bForce Issue a receipt fence even for a no-op.
	 * @param Changes Null for a snapshot or callers without a mutation journal.
	 * @return True when a transaction took ownership of these changes.
	 */
	bool Publish(const FOwnerFrame& Current, bool bForce = false, const TSet<FOwnerKey>* Changes = nullptr);
	bool Reply(ERTSControl Kind, FRTSStartWire& Body);
	bool Next(FOwnerPacket& Packet);
	const FOwnerFrame& Outgoing() const { return M_Outgoing; }
	bool Busy() const { return M_Outgoing.Revision != 0; }
	const FOwnerFrame& Confirmed() const { return M_Confirmed; }
	uint32 NextRevision() const { return M_LastRevision + 1; }
	uint32 Repairs() const { return M_Repairs; }

private:
	FOwnerFrame M_Confirmed;
	FOwnerFrame M_Outgoing;
	FRTSStartWire M_Bytes;
	uint32 M_LastRevision = 0;
	uint32 M_Repairs = 0;
	uint64 M_NextRepairStamp = 0;
	int32 M_Next = INDEX_NONE;
	int32 M_Count = 0;
	bool bM_Baseline = true;
	FString M_Hash;
	TArray<FOwnerKey> M_DigestOrder;
	void EncodeChanges(const FOwnerFrame& Current, const TSet<FOwnerKey>* Changes);
};
