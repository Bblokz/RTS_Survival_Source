// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTSNetSmokeScaleLines.h"
#include "RTS_Survival/Game/Net/Smoke/RTSNetSmokeFight.h"

#if RTS_WITH_MAP_TESTS

#include "Engine/NetConnection.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "RTS_Survival/DeveloperSettings.h"
#include "RTS_Survival/Game/Net/Smoke/RTSNetSmokeClientTracks.h"
#include "RTS_Survival/Game/Net/State/RTSNetHostPawnRegistry.h"
#include "RTS_Survival/Game/Net/State/RTSNetStateChannel.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSNetSmokeScaleLines, Log, All);

namespace RTSNetSmokeScaleLinesPrivate
{
	constexpr double MillisecondsPerSecond = 1000.0;
	constexpr double MicrosecondsPerSecond = 1000000.0;
	// One vehicle in two and one soldier in four gets STRACK lines: about a hundred units of a default drive,
	// five lines a second each on both sides.
	constexpr uint64 VehicleSampleEvery = 2;
	constexpr uint32 SoldierSampleEvery = 4;
	constexpr int32 MaxClientTrackLines = 400;
	// A unit faster than this is on the move.
	constexpr double MovingSpeedCmPerSecond = 20.0;

	bool GetIsVehicleSampled(const uint64 NetId)
	{
		// Mixed before the sample is taken: the ids of the vehicles of a run lie a fixed stride apart (8 in the
		// runs so far, a vehicle and its parts), and a sample from the low bits takes all of them or none
		// (run s5_scale3: ids 106, 114, ... and not one vehicle line). The same on both sides.
		const uint64 Mixed = (NetId * 0x9E3779B97F4A7C15ull) >> 40;
		return NetId != 0 && Mixed % VehicleSampleEvery == 0;
	}

	bool GetIsSoldierSampled(const FRTSNetSquadSlotId& SlotId)
	{
		return (SlotId.SquadId * 31u + static_cast<uint32>(SlotId.Slot)) % SoldierSampleEvery == 0;
	}

	/** The rule the channel's senders are given for this client: see ARTSNetStateChannel::RunSenderPasses. */
	FRTSNetMoveWatchRule MakeWatchRule(const ARTSNetStateChannel& Channel)
	{
		if (not Channel.GetHasClientView())
		{
			return FRTSNetMoveWatchRule();
		}
		const FRTSPlayerView& View = Channel.GetClientView();
		return FRTSNetMoveWatchRule::Make(View.Location, View.Forward, View.CosHalfFov,
		                                  DeveloperSettings::Optimization::DistanceAlwaysConsiderUnitInFOV);
	}

	/** Counts of one class of unit (soldiers or vehicles) of the drive. */
	struct FScaleClassCounts
	{
		int32 Alive = 0;
		int32 Near = 0;
		int32 Far = 0;
		int32 Watched = 0;
		int32 Moving = 0;
		int32 WatchedMoving = 0;

		void Add(const AActor& Unit, const bool bIsFar, const FRTSNetMoveWatchRule& WatchRule)
		{
			const bool bIsWatched = WatchRule.GetIsWatched(Unit.GetActorLocation());
			const bool bIsMoving = Unit.GetVelocity().SizeSquared() > MovingSpeedCmPerSecond * MovingSpeedCmPerSecond;
			++Alive;
			Near += bIsFar ? 0 : 1;
			Far += bIsFar ? 1 : 0;
			Watched += bIsWatched ? 1 : 0;
			Moving += bIsMoving ? 1 : 0;
			WatchedMoving += bIsWatched && bIsMoving ? 1 : 0;
		}
	};

	FString DescribeWaits(const TCHAR* const Prefix, const FRTSNetWaitWindow& Waits)
	{
		const FRTSNetWaitWindow::FStretch& Last = Waits.GetLast();
		const double MeanSeconds = Last.NumSent > 0 ? Last.WaitSumSeconds / Last.NumSent : 0.0;
		return FString::Printf(
			TEXT("%s_n=%d %s_mean_ms=%.1f %s_max_ms=%.1f %s_short_n=%d %s_short_min_ms=%.1f %s_unsent_ms=%.1f "
				"%s_left=%lld %s_longest_ms=%.1f %s_longest_unsent_ms=%.1f %s_order_passes=%d %s_ahead_ms=%.1f"),
			Prefix, Last.NumSent, Prefix, MeanSeconds * MillisecondsPerSecond, Prefix,
			Last.MaxWaitSeconds * MillisecondsPerSecond, Prefix, Last.NumSentWhenShort, Prefix,
			Last.MinWaitWhenShortSeconds * MillisecondsPerSecond, Prefix, Last.MaxUnsentSeconds * MillisecondsPerSecond,
			Prefix, Last.NumLeftUnsent, Prefix, Waits.GetLongestWaitSeconds() * MillisecondsPerSecond, Prefix,
			Waits.GetLongestUnsentSeconds() * MillisecondsPerSecond, Prefix, Last.NumPassesWithSentAndLeft, Prefix,
			Last.MaxSentAheadSeconds * MillisecondsPerSecond);
	}

	FString DescribeCost(const TCHAR* const Prefix, const FRTSNetCostWindow& Cost)
	{
		const FRTSNetCostWindow::FStretch& Last = Cost.GetLast();
		return FString::Printf(
			TEXT("%s_n=%d %s_avg_us=%.1f %s_p95_us=%.1f %s_max_us=%.1f %s_total_ms=%.2f %s_frames=%lld %s_longest_us=%.1f"),
			Prefix, Last.NumSamples, Prefix, Last.MeanSeconds * MicrosecondsPerSecond, Prefix,
			Last.Percentile95Seconds * MicrosecondsPerSecond, Prefix, Last.MaxSeconds * MicrosecondsPerSecond, Prefix,
			Cost.GetTotalSeconds() * MillisecondsPerSecond, Prefix, Cost.GetNumTotal(), Prefix,
			Cost.GetLongestSeconds() * MicrosecondsPerSecond);
	}

	void LogSchedLine(const ARTSNetStateChannel& Channel, const double NowSeconds)
	{
		const FRTSNetStateChannelStats& Stats = Channel.GetStats();
		const FRTSNetSendBudget& Budget = Channel.GetSendBudget();
		const FRTSNetMoveSender& Vehicles = Channel.GetMoveSender();
		const FRTSNetMoveSender& Soldiers = Channel.GetSoldierSender();
		const FRTSNetMoveSendStats& VehicleStats = Vehicles.GetStats();
		const FRTSNetMoveSendStats& SoldierStats = Soldiers.GetStats();
		// Cumulative but for the waits, which are of the last second that is over.
		UE_LOG(LogRTSNetSmokeScaleLines, Display,
		       TEXT("RTS_NET_SMOKE SCHED lt=%.3f t=%.4f budget=%.0f budget_move=%.0f tokens=%.0f tokens_move=%.0f "
			       "unseen_grace_ms=%.0f "
			       "held_over_budget=%lld held_not_ready=%lld saturated_frames=%lld "
			       "v_units=%d v_entries=%lld v_watched=%lld v_unseen=%lld v_deferred=%lld v_short=%lld v_ordered=%lld "
			       "v_cut=%lld v_left=%d s_units=%d s_entries=%lld s_watched=%lld s_unseen=%lld s_deferred=%lld "
			       "s_short=%lld s_ordered=%lld s_cut=%lld s_left=%d %s %s %s %s"),
		       NowSeconds, Channel.GetFrameHostSeconds(), Budget.GetBytesPerSecond(), Budget.GetMovementBytesPerSecond(),
		       Budget.GetAvailableBytes(), Budget.GetMovementAvailableBytes(),
		       Soldiers.GetUnseenGraceSeconds() * MillisecondsPerSecond, Stats.SendsHeldOverBudget,
		       Stats.SendsHeldConnectionNotReady, Stats.SaturatedFrames, Vehicles.GetNumUnits(), VehicleStats.EntriesSent,
		       VehicleStats.EntriesSentWatched, VehicleStats.EntriesSentUnseen, VehicleStats.EntriesDeferred,
		       VehicleStats.PassesShort, VehicleStats.PassesOrdered, VehicleStats.PassesCutShort,
		       VehicleStats.UnitsLeftInLastPass, Soldiers.GetNumUnits(), SoldierStats.EntriesSent,
		       SoldierStats.EntriesSentWatched, SoldierStats.EntriesSentUnseen, SoldierStats.EntriesDeferred,
		       SoldierStats.PassesShort, SoldierStats.PassesOrdered, SoldierStats.PassesCutShort,
		       SoldierStats.UnitsLeftInLastPass, *DescribeWaits(TEXT("vw"), Vehicles.GetWatchedWaits()),
		       *DescribeWaits(TEXT("vu"), Vehicles.GetUnseenWaits()), *DescribeWaits(TEXT("sw"), Soldiers.GetWatchedWaits()),
		       *DescribeWaits(TEXT("su"), Soldiers.GetUnseenWaits()));
	}

	void LogCostLine(const ARTSNetStateChannel& Channel, const double NowSeconds)
	{
		const FRTSNetHostCost& Cost = Channel.GetHostCost();
		UE_LOG(LogRTSNetSmokeScaleLines, Display,
		       TEXT("RTS_NET_SMOKE COST lt=%.3f t=%.4f v_units=%d s_units=%d %s %s %s %s"),
		       NowSeconds, Channel.GetFrameHostSeconds(), Channel.GetMoveSender().GetNumUnits(),
		       Channel.GetSoldierSender().GetNumUnits(), *DescribeCost(TEXT("tick"), Cost.Tick),
		       *DescribeCost(TEXT("units"), Cost.ReadUnits), *DescribeCost(TEXT("squads"), Cost.ReadSquads),
		       *DescribeCost(TEXT("passes"), Cost.SendPasses));
	}
}

void RTSNetSmoke::LogScaleHostTotals(UWorld& World, const ARTSNetStateChannel& Channel,
                                     const UNetConnection* const Connection,
                                     const TConstArrayView<FRTSNetSmokeScaleUnit> Units,
                                     const FRTSNetSmokeScaleCounters& Counters, const double NowSeconds)
{
	using namespace RTSNetSmokeScaleLinesPrivate;
	const FRTSNetMoveWatchRule WatchRule = MakeWatchRule(Channel);
	FScaleClassCounts Soldiers;
	FScaleClassCounts Vehicles;
	int32 NumSquads = 0;
	int32 NumNotSpawned = 0;
	for (const FRTSNetSmokeScaleUnit& Unit : Units)
	{
		const AActor* const Actor = Unit.Actor.Get();
		if (not IsValid(Actor))
		{
			NumNotSpawned += Unit.bWasSpawned ? 0 : 1;
			continue;
		}
		if (Unit.bIsVehicle)
		{
			Vehicles.Add(*Actor, Unit.bIsFar, WatchRule);
			continue;
		}
		const ASquadController* const Squad = Cast<ASquadController>(Actor);
		if (Squad == nullptr)
		{
			continue;
		}
		++NumSquads;
		for (const ASquadUnit* const Soldier : Squad->GetSquadUnitsForNetRoster())
		{
			if (IsValid(Soldier))
			{
				Soldiers.Add(*Soldier, Unit.bIsFar, WatchRule);
			}
		}
	}
	const FRTSNetStateChannelStats& Stats = Channel.GetStats();
	// Every byte counter is cumulative: the comparison takes the difference over the stretch it judges.
	// bytes_sent: payload of every batch (movement and heartbeats). out_total: what the engine put on the wire
	// for this connection, everything included.
	UE_LOG(LogRTSNetSmokeScaleLines, Display,
	       TEXT("RTS_NET_SMOKE SCALE side=host lt=%.3f t=%.4f phase=%d units=%d not_spawned=%d squads=%d soldiers=%d "
		       "soldiers_near=%d soldiers_far=%d soldiers_watched=%d soldiers_moving=%d soldiers_watched_moving=%d "
		       "vehicles=%d vehicles_near=%d vehicles_far=%d vehicles_watched=%d vehicles_moving=%d "
		       "vehicles_watched_moving=%d has_view=%d orders=%d refused=%d no_target=%d volleys=%d bytes_sent=%lld "
		       "move_bytes=%lld soldier_move_bytes=%lld roster_bytes=%lld world_bytes=%lld batches=%lld "
		       "soldier_batches=%lld roster_messages=%lld world_messages=%lld out_total=%d in_total=%d out_packets=%d "
		       "in_packets=%d out_lost=%d in_lost=%d"),
	       NowSeconds, Channel.GetFrameHostSeconds(), Counters.Phase, Units.Num(), NumNotSpawned, NumSquads,
	       Soldiers.Alive, Soldiers.Near, Soldiers.Far, Soldiers.Watched, Soldiers.Moving, Soldiers.WatchedMoving,
	       Vehicles.Alive, Vehicles.Near, Vehicles.Far, Vehicles.Watched, Vehicles.Moving, Vehicles.WatchedMoving,
	       WatchRule.bHasView ? 1 : 0, Counters.NumOrders, Counters.NumRefusedOrders, Counters.NumOrdersWithoutTarget,
	       Counters.NumVolleys, Stats.BytesSent, Stats.MoveBytesSent, Stats.SoldierMoveBytesSent, Stats.RosterBytesSent,
	       Stats.WorldBytesSent, Channel.GetMoveSender().GetStats().BatchesSent,
	       Channel.GetSoldierSender().GetStats().BatchesSent, Stats.RosterMessagesSent, Stats.WorldMessagesSent,
	       Connection != nullptr ? Connection->OutTotalBytes : -1, Connection != nullptr ? Connection->InTotalBytes : -1,
	       Connection != nullptr ? Connection->OutTotalPackets : -1,
	       Connection != nullptr ? Connection->InTotalPackets : -1,
	       Connection != nullptr ? Connection->OutTotalPacketsLost : -1,
	       Connection != nullptr ? Connection->InTotalPacketsLost : -1);
	LogSchedLine(Channel, NowSeconds);
	LogCostLine(Channel, NowSeconds);
}

namespace RTSNetFightTrackSources
{
	// The initial plan omits map pawns and squads created later by crew escape.
	void Collect(UWorld& World, TArray<FRTSNetSmokeScaleUnit>& Out)
	{
		for (TActorIterator<APawn> It(&World); It; ++It)
		{
			if (not FRTSNetHostPawnRegistry::GetIsUnitPawn(**It))
			{
				continue;
			}
			auto& Unit = Out.AddDefaulted_GetRef();
			Unit.Actor = *It;
			Unit.bIsVehicle = true;
		}
		for (TActorIterator<ASquadController> It(&World); It; ++It)
		{
			auto& Unit = Out.AddDefaulted_GetRef();
			Unit.Actor = *It;
			Unit.bIsVehicle = false;
		}
	}
}

void RTSNetSmoke::LogScaleHostTracks(UWorld& World, const ARTSNetStateChannel& Channel,
                                     const TConstArrayView<FRTSNetSmokeScaleUnit> Units, const double NowSeconds)
{
	using namespace RTSNetSmokeScaleLinesPrivate;
	// The time the channel stamped this frame's keyframes with; before it sends movement there is none.
	const double HostSeconds = Channel.GetFrameHostSeconds();
	if (HostSeconds <= 0.0)
	{
		return;
	}
	const FRTSNetMoveWatchRule WatchRule = MakeWatchRule(Channel);
	TArray<FRTSNetSmokeScaleUnit> FightSources;
	if ((FRTSNetSmokeFight::Enabled() || FRTSNetSmokeFight::LoadDrive()))
	{
		RTSNetFightTrackSources::Collect(World, FightSources);
	}
	const TConstArrayView<FRTSNetSmokeScaleUnit> Sources = (FRTSNetSmokeFight::Enabled() || FRTSNetSmokeFight::LoadDrive())
		? TConstArrayView<FRTSNetSmokeScaleUnit>(FightSources) : Units;
	for (const FRTSNetSmokeScaleUnit& Unit : Sources)
	{
		const AActor* const Actor = Unit.Actor.Get();
		if (not IsValid(Actor))
		{
			continue;
		}
		if (Unit.bIsVehicle)
		{
			const uint64 NetId = GetNetIdOfActor(World, *Actor);
			if (not GetIsVehicleSampled(NetId))
			{
				continue;
			}
			const FVector Location = Actor->GetActorLocation();
			FRTSNetUnitId UnitId;
			UnitId.Value = NetId;
			uint32 Resends = 0;
			const FRTSMoveSendRecord* const Record = Channel.GetMoveSender().FindRecord(UnitId, &Resends);
			// w: whether the sender takes the unit to be on the client's screen. far: of the block nobody looks at.
			// seq: how many entries the sender has made for the unit (wraps at 65536), stopped: whether the send
			// rule takes it to stand: the comparison counts from them what a unit that stands is sent.
			UE_LOG(LogRTSNetSmokeScaleLines, Display,
			       TEXT("RTS_NET_SMOKE STRACK side=host lt=%.3f t=%.4f key=N:%llu cls=v x=%.1f y=%.1f z=%.1f yaw=%.2f "
				       "spd=%.1f w=%d far=%d seq=%d stopped=%d resends=%u"),
			       NowSeconds, HostSeconds, NetId, Location.X, Location.Y, Location.Z, Actor->GetActorRotation().Yaw,
			       Actor->GetVelocity().Size(), WatchRule.GetIsWatched(Location) ? 1 : 0, Unit.bIsFar ? 1 : 0,
			       Record != nullptr ? static_cast<int32>(Record->NextSequence) : -1,
			       Record != nullptr && Record->bIsStopped ? 1 : 0, Resends);
			continue;
		}
		const ASquadController* const Squad = Cast<ASquadController>(Actor);
		if (Squad == nullptr)
		{
			continue;
		}
		for (const ASquadUnit* const Soldier : Squad->GetSquadUnitsForNetRoster())
		{
			FRTSNetSquadSlotId SlotId;
			bool bIsSent = false;
			if (not IsValid(Soldier) || not Channel.GetHostSquads().FindSlotOfSoldier(Soldier, SlotId, bIsSent)
				|| not GetIsSoldierSampled(SlotId))
			{
				continue;
			}
			const FVector Location = Soldier->GetActorLocation();
			// A soldier nobody sees moves in steps: fx fy fz is where the sender was told it is in between, at
			// step_t (FRTSNetSteppedMotion); x y z is where the actor is.
			double StepHostSeconds = HostSeconds;
			FVector FedPosition = Location;
			const bool bWasRead = Channel.GetHostSquads().FindLastReadOfSoldier(Soldier, StepHostSeconds, FedPosition);
			uint32 Resends = 0;
			const FRTSMoveSendRecord* const Record = Channel.GetSoldierSender().FindRecord(SlotId.ToUnitId(), &Resends);
			UE_LOG(LogRTSNetSmokeScaleLines, Display,
			       TEXT("RTS_NET_SMOKE STRACK side=host lt=%.3f t=%.4f key=Q:%u:%d cls=s x=%.1f y=%.1f z=%.1f yaw=%.2f "
				       "spd=%.1f w=%d far=%d sent=%d read=%d step_t=%.4f fx=%.1f fy=%.1f fz=%.1f seq=%d stopped=%d resends=%u"),
			       NowSeconds, HostSeconds, SlotId.SquadId, static_cast<int32>(SlotId.Slot), Location.X, Location.Y,
			       Location.Z, Soldier->GetActorRotation().Yaw, Soldier->GetVelocity().Size(),
			       WatchRule.GetIsWatched(Location) ? 1 : 0, Unit.bIsFar ? 1 : 0, bIsSent ? 1 : 0, bWasRead ? 1 : 0,
			       StepHostSeconds, FedPosition.X, FedPosition.Y, FedPosition.Z,
			       Record != nullptr ? static_cast<int32>(Record->NextSequence) : -1,
			       Record != nullptr && Record->bIsStopped ? 1 : 0, Resends);
		}
	}
}

int32 RTSNetSmoke::GetScaleClientUnitPlaces(UWorld& World, const ARTSNetStateChannel& Channel, TArray<FVector>& OutPlaces)
{
	const int32 NumBefore = OutPlaces.Num();
	const FRTSNetClientSquads& ClientSquads = Channel.GetClientSquads();
	for (int32 SoldierIndex = 0; SoldierIndex < ClientSquads.GetTable().Num(); ++SoldierIndex)
	{
		const FRTSNetClientSoldier& Soldier = ClientSquads.GetTable().GetSoldier(SoldierIndex);
		const AActor* const Puppet = Cast<AActor>(Soldier.Puppet.Get());
		const FRTSNetRosterSquadState* const SquadState = ClientSquads.GetRoster().FindSquad(Soldier.SlotId.SquadId);
		// Only soldiers of squads spawned during the match: the drive's, not the map's.
		if (IsValid(Puppet) && Soldier.bHasDrawn && SquadState != nullptr && not SquadState->Key.bIsMapName)
		{
			OutPlaces.Add(Puppet->GetActorLocation());
		}
	}
	for (TActorIterator<APawn> Iterator(&World); Iterator; ++Iterator)
	{
		const APawn* const Pawn = *Iterator;
		// A pawn of the map is no part of the drive: it was there before the match.
		if (IsValid(Pawn) && FRTSNetHostPawnRegistry::GetIsUnitPawn(*Pawn) && not Pawn->IsNetStartupActor()
			&& Channel.GetClientUnits().GetIsDrawn(Pawn))
		{
			OutPlaces.Add(Pawn->GetActorLocation());
		}
	}
	return OutPlaces.Num() - NumBefore;
}

void RTSNetSmoke::LogScaleClientTotals(UWorld& World, const ARTSNetStateChannel& Channel, const double NowSeconds)
{
	const FRTSNetClientSquads& ClientSquads = Channel.GetClientSquads();
	const FRTSNetClientUnits& ClientUnits = Channel.GetClientUnits();
	int32 NumPuppets = 0;
	int32 NumPuppetsDrawn = 0;
	for (int32 SoldierIndex = 0; SoldierIndex < ClientSquads.GetTable().Num(); ++SoldierIndex)
	{
		const FRTSNetClientSoldier& Soldier = ClientSquads.GetTable().GetSoldier(SoldierIndex);
		const bool bHasPuppet = IsValid(Cast<AActor>(Soldier.Puppet.Get()));
		NumPuppets += bHasPuppet ? 1 : 0;
		NumPuppetsDrawn += bHasPuppet && Soldier.bHasDrawn ? 1 : 0;
	}
	int32 NumVehicles = 0;
	int32 NumVehiclesDrawn = 0;
	for (TActorIterator<APawn> Iterator(&World); Iterator; ++Iterator)
	{
		const APawn* const Pawn = *Iterator;
		if (not IsValid(Pawn) || not FRTSNetHostPawnRegistry::GetIsUnitPawn(*Pawn))
		{
			continue;
		}
		++NumVehicles;
		NumVehiclesDrawn += ClientUnits.GetIsDrawn(Pawn) ? 1 : 0;
	}
	const FRTSHostClockEstimate& Clock = Channel.GetHostClock();
	const FRTSNetStateChannelStats& Stats = Channel.GetStats();
	UE_LOG(LogRTSNetSmokeScaleLines, Display,
	       TEXT("RTS_NET_SMOKE SCALE side=client lt=%.3f t=%.4f has_t=%d soldiers=%d puppets=%d puppets_drawn=%d "
		       "vehicles=%d vehicles_drawn=%d render_delay_ms=%.1f jitter_delay_ms=%.1f lateness_ms=%.1f "
		       "batches_received=%lld acks_sent=%lld"),
	       NowSeconds, ClientSquads.GetHasRenderTime() ? ClientSquads.GetRenderHostSeconds() : -1.0,
	       ClientSquads.GetHasRenderTime() ? 1 : 0, ClientSquads.GetTable().Num(), NumPuppets, NumPuppetsDrawn,
	       NumVehicles, NumVehiclesDrawn, Clock.GetAppliedInterpolationDelay() * 1000.0,
	       Channel.GetRenderDelayRule().GetWantedDelaySeconds() * 1000.0,
	       Channel.GetRenderDelayRule().GetLatenessSeconds() * 1000.0, Stats.BatchesReceived, Stats.AcksSent);
}

void RTSNetSmoke::LogScaleClientTracks(UWorld& World, const ARTSNetStateChannel& Channel, const double NowSeconds)
{
	using namespace RTSNetSmokeScaleLinesPrivate;
	const FRTSNetClientSquads& ClientSquads = Channel.GetClientSquads();
	const FRTSNetClientUnits& ClientUnits = Channel.GetClientUnits();
	int32 NumLines = 0;
	if (ClientUnits.GetHasRenderTime())
	{
		for (TActorIterator<APawn> Iterator(&World); Iterator && NumLines < MaxClientTrackLines; ++Iterator)
		{
			const APawn* const Pawn = *Iterator;
			if (not IsValid(Pawn) || not FRTSNetHostPawnRegistry::GetIsUnitPawn(*Pawn))
			{
				continue;
			}
			const uint64 NetId = GetNetIdOfActor(World, *Pawn);
			if (not GetIsVehicleSampled(NetId))
			{
				continue;
			}
			++NumLines;
			const FVector Location = Pawn->GetActorLocation();
			UE_LOG(LogRTSNetSmokeScaleLines, Display,
			       TEXT("RTS_NET_SMOKE STRACK side=client lt=%.3f t=%.4f key=N:%llu cls=v x=%.1f y=%.1f z=%.1f yaw=%.2f "
				       "driven=%d"),
			       NowSeconds, ClientUnits.GetRenderHostSeconds(), NetId, Location.X, Location.Y, Location.Z,
			       Pawn->GetActorRotation().Yaw, ClientUnits.GetIsDrawn(Pawn) ? 1 : 0);
		}
	}
	if (not ClientSquads.GetHasRenderTime())
	{
		return;
	}
	for (int32 SoldierIndex = 0; SoldierIndex < ClientSquads.GetTable().Num() && NumLines < MaxClientTrackLines;
	     ++SoldierIndex)
	{
		const FRTSNetClientSoldier& Soldier = ClientSquads.GetTable().GetSoldier(SoldierIndex);
		const AActor* const Puppet = Cast<AActor>(Soldier.Puppet.Get());
		if (not IsValid(Puppet) || not GetIsSoldierSampled(Soldier.SlotId))
		{
			continue;
		}
		++NumLines;
		const FVector Location = Puppet->GetActorLocation();
		UE_LOG(LogRTSNetSmokeScaleLines, Display,
		       TEXT("RTS_NET_SMOKE STRACK side=client lt=%.3f t=%.4f key=Q:%u:%d cls=s x=%.1f y=%.1f z=%.1f yaw=%.2f "
			       "driven=%d keyframes=%d hidden=%d"),
		       NowSeconds, ClientSquads.GetRenderHostSeconds(), Soldier.SlotId.SquadId,
		       static_cast<int32>(Soldier.SlotId.Slot), Location.X, Location.Y, Location.Z, Puppet->GetActorRotation().Yaw,
		       Soldier.bHasDrawn ? 1 : 0, Soldier.Timeline.GetNumKeyframes(), Puppet->IsHidden() ? 1 : 0);
	}
}

#endif // RTS_WITH_MAP_TESTS
