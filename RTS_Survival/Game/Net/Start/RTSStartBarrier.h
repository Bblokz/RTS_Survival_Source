#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Game/Net/State/RTSNetMoveEntry.h"
#include "RTS_Survival/Game/Net/State/RTSNetWorldRecords.h"

namespace RTSStart
{
	constexpr int64 Second = 1000000;
	constexpr int64 Fresh = 300000;
	constexpr int32 Samples = 12;
	constexpr int32 MaxClasses = 4096;
	constexpr int32 MaxManifest = 1024 * 1024;
	constexpr uint32 Prerequisites = 0x0f; // frozen world, inventory, preload, clock
	inline int64 Now()
	{
		return int64(FPlatformTime::Seconds() * Second);
	}
}

struct FRTSReadyReport
{
	uint32 Protocol = FRTSNetWireSetup::CurrentProtocolVersion;
	uint32 Format = FRTSNetWorldRecordWire::FormatVersion;
	FString Map, PackageHash, SetupHash, ManifestHash, FailedKey;
	uint32 MapCount = 0, Checksum = 0, Classes = 0, Loaded = 0, Events = 0;
	uint32 Epoch = 1, Samples = 0, Rtt = 0, Uncertainty = 0, Mask = 0;
};

struct FRTSStartFailure
{
	FString Field, Expected, Actual;
	bool Failed() const { return not Field.IsEmpty(); }
	static FRTSStartFailure Compare(const FRTSReadyReport& Host, const FRTSReadyReport& Guest);
	static FRTSStartFailure Check(const FRTSReadyReport& Report);
};

/** @brief Use monotonic probes independently of the delayed render clock. */
struct FRTSMatchClock
{
	struct FSample
	{
		int64 Rtt, Offset, Received;
	};
	TArray<FSample> Window;
	int64 Offset = 0;
	uint32 LastId = 0;
	/**
	 * @brief Remove time spent serving the probe before ranking samples.
	 * @param Id Increasing guest probe number.
	 * @param Sent Guest departure in microseconds.
	 * @param Arrival Host arrival.
	 * @param Reply Host departure.
	 * @param Received Guest arrival.
	 */
	void Add(uint32 Id, int64 Sent, int64 Arrival, int64 Reply, int64 Received);
	bool Settle(int64 Now, FRTSReadyReport& Report);
};

enum class ERTSStartPhase : uint8
{
	Reserved, Loading, Comparing, Reported, Armed, Committed, Running, Presenting, Failed
};

struct FRTSStartProposal
{
	uint32 Attempt = 0, Epoch = 1, BaseTick = 0;
	int64 Instant = 0;
	FString Digest;
	bool operator==(const FRTSStartProposal&) const = default;
};

/** @brief One instance per round, including future resume rounds with a nonzero base tick. */
struct FRTSStartBarrier
{
	ERTSStartPhase Phase = ERTSStartPhase::Reserved;
	FRTSStartProposal Proposal;
	bool bSeen = false;
	bool bPresented = false;
	bool AcceptPresentation(const FRTSStartProposal& Echo, int64 Now);
	bool GuestCanPresent(int64 Now, int64 LastEcho) const;
	/**
	 * @brief Distinguish the host inventory deadline from remote loading and clock convergence.
	 * @param Elapsed Real microseconds since installation.
	 * @param bLoaded Local inventory and transport available.
	 * @param bWaitingForGuest Host still lacks Ready.
	 * @param SinceGuestLoad Real microseconds since Loaded, negative until receipt.
	 * @return Empty while within budget, otherwise the failing phase.
	 */
	static FString Deadline(int64 Elapsed, bool bLoaded, bool bWaitingForGuest, int64 SinceGuestLoad);
	static int64 ChooseInstant(int64 Now, uint32 Rtt);
	bool Report(bool bHost);
	bool Arm(int64 Now, uint32 Rtt);
	bool AcceptArm(const FRTSStartProposal& Offer, int64 Now);
	bool Commit(const FRTSStartProposal& Echo, int64 Now, bool bHost);
	bool Seen(const FRTSStartProposal& Echo, int64 Now);
	bool Release(int64 Now, bool bHost);
};
