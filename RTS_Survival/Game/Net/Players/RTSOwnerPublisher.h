#pragma once

#include "RTSOwnerWire.h"

/** @brief Retain one immutable transaction until the owning guest acknowledges its exact contents. */
class FRTSOwnerPublisher
{
public:
	bool Publish(const FOwnerFrame& Current, bool bForce = false);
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
	void EncodeChanges(const FOwnerFrame& Current);
};
