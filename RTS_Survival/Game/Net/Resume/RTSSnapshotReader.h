#pragma once

#include "RTSResumeWire.h"

struct FRTSResumeRow
{
	uint8 Kind = 0;
	uint64 Key = 0;
	TArray<uint8> Data;
};

/** @brief A section cannot advance until the replica resolves references and re-encodes actual applied facts. */
class IRTSReplicaSection
{
public:
	virtual ~IRTSReplicaSection() = default;
	virtual bool Start(ERTSSnapshotSection Section, bool bReplacement) = 0;
	virtual bool Apply(const FRTSResumeRow& Row) = 0;
	virtual ERTSApplyResult Resolve() = 0;
	virtual bool Observe(uint8 Kind, uint64 Key, TArray<uint8>& Canonical) const = 0;
};

/** @brief Pause pump feeds ordered chunks and gives unresolved engine GUIDs bounded time to map. */
struct FRTSSnapshotReader : FRTSSectionCursor
{
	FRTSStartWire Block;
	uint32 Rows = 0, Reported = 0;
	uint8 LastKind = 0;
	uint64 LastKey = 0;
	int64 LastProgress = 0;
	bool bApplying = false, bReadingBack = false, bRepair = false;
	bool bFailed = false;
	bool Begin(FRTSStartWire& Body, const FRTSSnapshotManifest& Expected, int64 Now);
	bool Part(FRTSStartWire& Body, int64 Now);
	bool End(FRTSStartWire& Body);
	/** @brief Keep pause responsive when a large army resolves in one frame.
	 * @param Replica Explicit paused construction and observation adapter.
	 * @param Now Monotonic time.
	 * @param Send Budgeted reliable enqueue.
	 * @return False discards this replica.
	 */
	bool Pump(IRTSReplicaSection& Replica, int64 Now, TFunctionRef<bool(ERTSControl, const FRTSStartWire&)> Send);
private:
	bool Process(IRTSReplicaSection& Replica);
	bool Row(IRTSReplicaSection& Replica);
	void ResetBlock(int64 Now);
};
