#pragma once

#include "RTSReconnectCoordinator.h"
#include "RTSResumeStream.h"
#include "RTSReturnSeat.h"
#include "RTSResumeSmoke.h"

struct FRTSMatchStart;

/** @brief Owned by S1 in marked co-op worlds. The lobby retains the seat through fresh guest travel. */
struct FRTSResumeSession
{
	#if RTS_WITH_MAP_TESTS
	TSharedPtr<FRTSResumeSmoke> Smoke;
#endif
	FRTSReconnectCoordinator Host;
	TSharedPtr<FRTSReturnSeat> Seat;
	TSharedPtr<IRTSResumeProviders> Providers;
	FRTSSnapshotWriter Writer;
	FRTSSnapshotReader Reader;
	FRTSResumeStreamState StreamState;
	FRTSSnapshotManifest Expected;
	uint32 LastGuestCommit = 0;
	int32 ReplicationCursor = 0;
	int64 NextRefresh = 0;
	TMap<uint32, uint8> FocusByRequest;
	bool bLocalBindings = false, bAwaitingRights = false;
	bool bReturning = false, bGuestLost = false, bEnd = false;
	bool bInventory = false, bSlots = false, bLocalReady = false, bRemoteReady = false;
	bool bReplica = false, bPausedReport = false;
	FString Failure;
	uint32 ScheduledFailure = 0;
	// Local presentation keys must never resolve to a replacement guest's runtime actors.
	TMap<TWeakObjectPtr<AActor>, uint64> LocalSubjects;
	uint32 SubjectSerial = 0;

	static bool InDebrief(const FRTSMatchStart* Start);

	bool NeedsFailureCleanup(const uint32 Generation) const
	{
		return bReturning && Host.Generation == Generation && not bGuestLost;
	}

	bool PreLogin(UWorld& World, const FString& Options);
	bool Login(FRTSMatchStart& Start, UNetConnection& Connection, const FString& Options);
	void Lost(FRTSMatchStart& Start, uint32 Generation);
	bool Pump(FRTSMatchStart& Start, UWorld& World, int64 Now);
	bool BeforeTick(FRTSMatchStart& Start, UWorld& World);
	/** @brief Dispatch only after S1 validates owner, nonce, generation and sequence.
	 * @param Start Current world context.
	 * @param Kind S1 control discriminator.
	 * @param Body Opened payload at its first byte.
	 * @param bReliable False for replaceable samples.
	 * @return True when S7 consumed or rejected the packet.
	 */
	bool Receive(FRTSMatchStart& Start, ERTSControl Kind, FRTSStartWire& Body, bool bReliable);
	void Adopt(FRTSMatchStart& Start, const FRTSControlHeader& Header);
	void Focus(uint8 Owner);
	bool Blocked() const
	{
		return bGuestLost || bReturning || not Host.Playing();
	}

private:
#if RTS_WITH_MAP_TESTS
	bool InjectOldOrder(FRTSMatchStart& Start) const;
#endif
	void SendHeartbeat(FRTSMatchStart& Start, int64 Now);
	void ClearSnapshot();
	void Revoke(FRTSMatchStart& Start);
	bool MapReady(ARTSNetStateChannel& Channel);
	void TransferBlocks(FRTSMatchStart& Start, ARTSNetStateChannel& Channel, int64 Now);
	void Present(FRTSMatchStart& Start, UWorld& World, int64 Now);
#if RTS_WITH_MAP_TESTS
	void DriveSmoke(FRTSMatchStart& Start, UWorld& World);
#endif
	void Finish(FRTSMatchStart& Start, UWorld& World, int64 Now);
	void Pause(FRTSMatchStart& Start, UWorld& World, int64 Now);
	void Transfer(FRTSMatchStart& Start, UWorld& World, int64 Now);
	void Report(FRTSMatchStart& Start, int64 Now);
	bool PrepareReplica(FRTSMatchStart& Start, UWorld& World, int64 Now);
	bool Handle(FRTSMatchStart& Start, ERTSControl Kind, FRTSStartWire& Body, int64 Now);
	bool ReadPause(FRTSMatchStart& Start, FRTSStartWire& Body);
	bool Ready(FRTSMatchStart& Start, FRTSStartWire& Body, int64 Now);
	bool Proposal(FRTSMatchStart& Start, ERTSControl Kind, FRTSStartWire& Body, int64 Now);
};
