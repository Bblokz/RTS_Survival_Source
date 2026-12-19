#pragma once

#include "RTSOwnerWire.h"

/** @brief Commit only complete snapshots. Actor resolution happens at read time, even after a late spawn. */
class FRTSOwnerMirror
{
public:
	/** @brief Keep the previous display intact during repair.
	 * @param Kind Reliable host control after envelope checks.
	 * @param Body Payload positioned at its first byte.
	 * @param Reply Only populated on completion or repair.
	 * @return False for invalid host traffic.
	 */
	bool Receive(ERTSControl Kind, FRTSStartWire& Body, TOptional<FOwnerPacket>& Reply);
	bool AcceptNotice(const FOwnerNotice& Notice, uint64 Now);
	const FOwnerFrame& Frame() const { return M_Current; }
	bool Pending(uint32 ReceiptRevision) const { return not ReceiptRevision || ReceiptRevision > M_Current.Revision; }
	bool Ready() const { return M_Current.Revision && not bM_Repair; }
const TArray<FOwnerKey>* Changes() const
	{
		return bM_Baseline ? nullptr : &M_Changes;
	}
private:
	TArray<FOwnerKey> M_Changes;
	FOwnerFrame M_Current;
	FRTSStartWire M_Parts;
	uint32 M_Transaction = 0;
	uint32 M_Count = 0;
	uint32 M_LastNotice = 0;
	uint64 M_Stamp = 0;
	int32 M_Size = 0;
	int32 M_Index = 0;
	bool bM_Baseline = false;
	bool bM_Gap = false;
	bool bM_Repair = false;
	bool Start(FRTSStartWire& Body);
	bool Append(FRTSStartWire& Body);
	bool Decode(FOwnerFrame& Candidate);
	bool Finish(FRTSStartWire& Body, FOwnerPacket& Reply);
};
