// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTSNetSmokeStateProbes.h"

#if RTS_WITH_MAP_TESTS

#include "Engine/NetConnection.h"
#include "Engine/NetDriver.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "RTS_Survival/Game/Net/State/RTSNetHostPawnRegistry.h"
#include "RTS_Survival/Game/Net/State/RTSNetStateChannel.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSNetSmokeState, Log, All);

namespace RTSNetSmokeStateProbesPrivate
{
	// A batch younger than this may still be on its way: it says nothing about loss yet.
	constexpr double AckSettleSeconds = 1.0;
	constexpr double MillisecondsPerSecond = 1000.0;

	/** The vehicle and aircraft pawns of a world: the unit pawns the state channel carries. Soldiers are not counted. */
	struct FUnitPawnCounts
	{
		int32 Total = 0;
		// Host: pawns the engine sends. Client: pawns marked as replicating, also copies nobody drives.
		int32 Replicating = 0;
		// Pawns with an open actor channel on the connection to the other process: the ones that really arrived.
		int32 WithChannel = 0;
	};

	/** @return The connection to the other process: the host's first client, or the client's host; may be null. */
	UNetConnection* GetConnectionToOtherSide(const UWorld& World, const bool bIsHost)
	{
		UNetDriver* const NetDriver = World.GetNetDriver();
		if (not IsValid(NetDriver))
		{
			return nullptr;
		}
		if (not bIsHost)
		{
			return NetDriver->ServerConnection;
		}
		for (UNetConnection* Connection : NetDriver->ClientConnections)
		{
			if (IsValid(Connection))
			{
				return Connection;
			}
		}
		return nullptr;
	}

	FUnitPawnCounts CountUnitPawns(UWorld& World, UNetConnection* Connection)
	{
		FUnitPawnCounts Counts;
		for (TActorIterator<APawn> Iterator(&World); Iterator; ++Iterator)
		{
			APawn* const Pawn = *Iterator;
			if (not IsValid(Pawn) || not FRTSNetHostPawnRegistry::GetIsUnitPawn(*Pawn))
			{
				continue;
			}
			++Counts.Total;
			Counts.Replicating += Pawn->GetIsReplicated() ? 1 : 0;
			const bool bHasChannel = Connection != nullptr && Connection->FindActorChannelRef(TWeakObjectPtr<AActor>(Pawn)) != nullptr;
			Counts.WithChannel += bHasChannel ? 1 : 0;
		}
		return Counts;
	}

	/** @return The first state channel of the world that is of this side, or null. */
	const ARTSNetStateChannel* FindStateChannel(UWorld& World, const bool bIsHost)
	{
		for (TActorIterator<ARTSNetStateChannel> Iterator(&World); Iterator; ++Iterator)
		{
			const ARTSNetStateChannel* const Channel = *Iterator;
			if (IsValid(Channel) && Channel->GetIsHostSide() == bIsHost)
			{
				return Channel;
			}
		}
		return nullptr;
	}

	void LogHostLine(const ARTSNetStateChannel& Channel, const UNetConnection* Connection, const int32 DigestIndex,
	                 const double NowSeconds, const FUnitPawnCounts& Pawns)
	{
		const FRTSNetStateChannelStats& Stats = Channel.GetStats();
		const FRTSNetSentBatchRing& Sent = Channel.GetSentBatches();
		int64 SettledSent = 0;
		int64 SettledAcked = 0;
		Sent.GetSettledCounts(NowSeconds, AckSettleSeconds, SettledSent, SettledAcked);
		UE_LOG(LogRTSNetSmokeState, Display,
		       TEXT("RTS_NET_SMOKE STATE i=%d t=%.3f side=host channel=1 host_start=%.6f sent=%lld acked=%lld "
			       "settled_sent=%lld settled_acked=%lld rtt_avg_ms=%.1f rtt_max_ms=%.1f rtt_sum_ms=%.1f rtt_count=%lld "
			       "acks_received=%lld "
			       "acks_refused=%lld held_not_ready=%lld held_over_budget=%lld saturated_frames=%lld bytes_sent=%lld "
			       "budget=%.0f budget_movement=%.0f net_speed=%d client_answered=%d pawns_set_up=%d unit_pawns=%d unit_pawns_replicating=%d "
			       "unit_pawns_with_channel=%d"),
		       DigestIndex, NowSeconds, Stats.HostClockStartSeconds, Sent.GetNumSent(), Sent.GetNumAcked(),
		       SettledSent, SettledAcked, Sent.GetMeanRoundTripSeconds() * MillisecondsPerSecond,
		       Sent.GetMaxRoundTripSeconds() * MillisecondsPerSecond,
		       Sent.GetRoundTripSumSeconds() * MillisecondsPerSecond, Sent.GetNumRoundTrips(), Stats.AcksReceived,
		       Stats.AcksRefused,
		       Stats.SendsHeldConnectionNotReady, Stats.SendsHeldOverBudget, Stats.SaturatedFrames, Stats.BytesSent,
		       Channel.GetSendBudget().GetBytesPerSecond(), Channel.GetSendBudget().GetMovementBytesPerSecond(),
		       Connection != nullptr ? Connection->CurrentNetSpeed : -1, Channel.GetHasClientAnswered() ? 1 : 0,
		       Channel.GetNumUnitPawnsSetUp(), Pawns.Total, Pawns.Replicating, Pawns.WithChannel);
	}

	void LogClientLine(const ARTSNetStateChannel& Channel, const int32 DigestIndex, const double NowSeconds,
	                   const FUnitPawnCounts& Pawns)
	{
		const FRTSNetStateChannelStats& Stats = Channel.GetStats();
		const FRTSHostClockEstimate& Clock = Channel.GetHostClock();
		// The clock as it stands at the time of this line, not at the arrival of a batch: what a unit drawn in
		// this frame would get. Peeked, so the line does not change the clock it measures.
		UE_LOG(LogRTSNetSmokeState, Display,
		       TEXT("RTS_NET_SMOKE STATE i=%d t=%.3f side=client channel=1 received=%lld refused=%lld acks_sent=%lld "
			       "acks_not_sent=%lld has_clock=%d est_host_time=%.6f est_local_t=%.6f clock_samples=%d "
			       "clock_epoch=%d unit_pawns=%d unit_pawns_replicating=%d unit_pawns_with_channel=%d"),
		       DigestIndex, NowSeconds, Stats.BatchesReceived, Stats.BatchesRefused, Stats.AcksSent,
		       Stats.AcksNotSent, Clock.GetHasSample() ? 1 : 0, Channel.PeekHostTime(NowSeconds),
		       NowSeconds, Clock.GetNumSamples(), static_cast<int32>(Clock.GetHostTimeEpoch()),
		       Pawns.Total, Pawns.Replicating, Pawns.WithChannel);
	}
}

void RTSNetSmoke::LogStateLine(UWorld& World, const bool bIsHost, const int32 DigestIndex, const double NowSeconds)
{
	using namespace RTSNetSmokeStateProbesPrivate;
	UNetConnection* const Connection = GetConnectionToOtherSide(World, bIsHost);
	const FUnitPawnCounts Pawns = CountUnitPawns(World, Connection);
	const ARTSNetStateChannel* const Channel = FindStateChannel(World, bIsHost);
	if (Channel == nullptr)
	{
		// The pawn counts are still worth a line: without a channel no pawn was set up for the stream.
		UE_LOG(LogRTSNetSmokeState, Display,
		       TEXT("RTS_NET_SMOKE STATE i=%d t=%.3f side=%s channel=0 unit_pawns=%d unit_pawns_replicating=%d "
			       "unit_pawns_with_channel=%d"),
		       DigestIndex, NowSeconds, bIsHost ? TEXT("host") : TEXT("client"), Pawns.Total, Pawns.Replicating,
		       Pawns.WithChannel);
		return;
	}
	if (bIsHost)
	{
		LogHostLine(*Channel, Connection, DigestIndex, NowSeconds, Pawns);
		return;
	}
	LogClientLine(*Channel, DigestIndex, NowSeconds, Pawns);
}

#endif // RTS_WITH_MAP_TESTS
