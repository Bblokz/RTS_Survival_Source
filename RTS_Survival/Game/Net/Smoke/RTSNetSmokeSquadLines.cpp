// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Game/Net/Smoke/RTSNetSmokeSquadLines.h"

#if RTS_WITH_MAP_TESTS

#include "RTS_Survival/Game/Net/Events/RTSNetClientDeaths.h"
#include "Engine/NetConnection.h"
#include "Engine/NetDriver.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Camera/PlayerCameraManager.h"
#include "RTS_Survival/DeveloperSettings.h"
#include "GameFramework/MovementComponent.h"
#include "RTS_Survival/Game/Net/State/RTSNetStateChannel.h"
#include "RTS_Survival/Game/Players/RTSPlayerViewsSubsystem.h"
#include "RTS_Survival/RTSComponents/SelectionComponent.h"
#include "RTS_Survival/RTSComponents/RTSOptimizer/RTSOptimizer.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSNetSmokeSquadLines, Log, All);

namespace RTSNetSmokeSquadLinesPrivate
{
	// Most lines of one kind the client writes per pass. Squads spawned during the match go first, the newest
	// of them first: those are the ones a drive judges. What did not fit is counted in the SOLDIERS line.
	constexpr int32 MaxClientSquadLines = 48;
	constexpr int32 MaxClientTrackLines = 120;
	constexpr double MillisecondsPerSecond = 1000.0;

	/** What a client's world holds of soldiers, by where each came from. */
	struct FClientSoldierCounts
	{
		int32 Total = 0;
		int32 DeathBodies = 0;
		int32 OfTheMap = 0;
		int32 Puppets = 0;
		int32 FromEngine = 0;
		// Puppets whose selection component lets them be selected, and of those the ones that are hidden.
		int32 PuppetsSelectable = 0;
		int32 HiddenPuppetsSelectable = 0;
	};

	bool GetIsSelectable(const ASquadUnit& Soldier)
	{
		const USelectionComponent* const Selection = Soldier.GetSelectionComponent();
		return IsValid(Selection) && Selection->GetCanBeSelected();
	}

	/** @return Whether the gameplay takes a place to be in the client's view; the view's own cone without that rule. */
	bool GetIsInClientView(const UWorld& World, const FRTSPlayerView& ClientView, const FVector& Location)
	{
		const URTSPlayerViewsSubsystem* const PlayerViews = World.GetSubsystem<URTSPlayerViewsSubsystem>();
		if (PlayerViews != nullptr && PlayerViews->GetNumRemoteViews() > 0)
		{
			// What URTSOptimizer and ASquadUnit ask: the screen's corners and the ground close to the camera count.
			return PlayerViews->GetIsInAnyRemoteView(Location);
		}
		return FRTSNetViewRule::GetIsInView(ClientView, Location);
	}

	FClientSoldierCounts CountClientSoldiers(UWorld& World, const FRTSNetClientSquads& ClientSquads)
	{
		FClientSoldierCounts Counts;
		const auto* const Ledger = FRTSNetDeathLedger::Get(&World);
		for (TActorIterator<ASquadUnit> Iterator(&World); Iterator; ++Iterator)
		{
			const ASquadUnit* const Soldier = *Iterator;
			if (not IsValid(Soldier))
			{
				continue;
			}
			++Counts.Total;
			const bool bIsOfTheMap = Soldier->IsNetStartupActor();
			// Asked of the channel's own list, which only a roster message of the host fills.
			const bool bIsPuppet = not bIsOfTheMap && ClientSquads.GetIsPuppet(Soldier);
			Counts.OfTheMap += bIsOfTheMap ? 1 : 0;
			Counts.Puppets += bIsPuppet ? 1 : 0;
			// Slot ids can be reused. Match the exact former puppet, including the wait before playback.
			if (not bIsOfTheMap && not bIsPuppet && Soldier->GetLocalRole() == ROLE_Authority
				&& Soldier->GetIsHostDrivenPuppet() && Ledger && Ledger->IsSoldierDeathBody(*Soldier))
			{
				++Counts.DeathBodies;
				continue;
			}
			const bool bIsSelectablePuppet = bIsPuppet && GetIsSelectable(*Soldier);
			Counts.PuppetsSelectable += bIsSelectablePuppet ? 1 : 0;
			Counts.HiddenPuppetsSelectable += bIsSelectablePuppet && Soldier->IsHidden() ? 1 : 0;
			// A soldier the engine replicated is no authority here; one this client spawned is.
			Counts.FromEngine += not bIsOfTheMap && not bIsPuppet && Soldier->GetLocalRole() != ROLE_Authority ? 1 : 0;
		}
		return Counts;
	}

	/** The squad ids of the client's roster: spawned squads before squads of the map, high ids before low ones. */
	TArray<uint32> GetSquadIdsNewestSpawnedFirst(const FRTSNetClientRoster& Roster)
	{
		TArray<uint32> SquadIds;
		Roster.GetSquads().GenerateKeyArray(SquadIds);
		SquadIds.Sort([&Roster](const uint32 Left, const uint32 Right)
		{
			const bool bIsLeftOfMap = Roster.GetSquads()[Left].Key.bIsMapName;
			const bool bIsRightOfMap = Roster.GetSquads()[Right].Key.bIsMapName;
			return bIsLeftOfMap != bIsRightOfMap ? bIsRightOfMap : Left > Right;
		});
		return SquadIds;
	}

	int32 CountPuppetsOfSquad(const FRTSNetClientSoldierTable& Table, const uint32 SquadId)
	{
		int32 NumPuppets = 0;
		for (int32 SoldierIndex = 0; SoldierIndex < Table.Num(); ++SoldierIndex)
		{
			const FRTSNetClientSoldier& Soldier = Table.GetSoldier(SoldierIndex);
			NumPuppets += Soldier.SlotId.SquadId == SquadId && Soldier.Puppet.IsValid() ? 1 : 0;
		}
		return NumPuppets;
	}
}

bool RTSNetSmoke::GetSmokeViews(UWorld& World, const ARTSNetStateChannel* Channel, FRTSPlayerView& OutClientView,
                                FRTSPlayerView& OutHostView)
{
	const APlayerController* const LocalController = World.GetFirstPlayerController();
	const bool bHasViews = Channel != nullptr && Channel->GetHasClientView() && IsValid(LocalController)
		&& IsValid(LocalController->PlayerCameraManager);
	if (not bHasViews)
	{
		return false;
	}
	OutClientView = Channel->GetClientView();
	FVector ViewLocation = FVector::ZeroVector;
	FRotator ViewRotation = FRotator::ZeroRotator;
	LocalController->GetPlayerViewPoint(ViewLocation, ViewRotation);
	// As URTSPlayerViewsSubsystem reads the local camera.
	OutHostView.Location = ViewLocation;
	OutHostView.Forward = ViewRotation.Vector();
	OutHostView.CosHalfFov = FMath::Cos(FMath::DegreesToRadians(LocalController->PlayerCameraManager->GetFOVAngle() * 0.5f));
	return true;
}

bool RTSNetSmoke::GetIsSeenByView(const FRTSPlayerView& View, const FVector& Location)
{
	return FRTSNetViewRule::GetIsInView(View, Location)
		|| FVector::DistSquared(View.Location, Location) <= DeveloperSettings::Optimization::DistanceAlwaysConsiderUnitInFOVSquared;
}

FString RTSNetSmoke::DescribeHostOptimizer(UWorld& World, const ARTSNetStateChannel* Channel, const AActor& Unit)
{
	FRTSPlayerView ClientView;
	FRTSPlayerView HostView;
	const bool bHasViews = GetSmokeViews(World, Channel, ClientView, HostView);
	const FVector Location = Unit.GetActorLocation();
	const URTSOptimizer* const Optimizer = Unit.FindComponentByClass<URTSOptimizer>();
	// The slowest of the unit's movement components: what the optimizer's hook for a client's view sets back
	// to the base rate. Minus one for a unit without one.
	float SlowestMovementTick = -1.f;
	TInlineComponentArray<UMovementComponent*> Movements(&Unit);
	for (const UMovementComponent* const Movement : Movements)
	{
		SlowestMovementTick = FMath::Max(SlowestMovementTick, Movement->GetComponentTickInterval());
	}
	return FString::Printf(TEXT("views=%d cv=%d hv=%d optimizer=%d level=%d rv=%d mvt_tick=%.2f actor_tick=%.2f"),
	                       bHasViews ? 1 : 0,
	                       bHasViews && RTSNetSmokeSquadLinesPrivate::GetIsInClientView(World, ClientView, Location) ? 1 : 0,
	                       bHasViews && GetIsSeenByView(HostView, Location) ? 1 : 0, Optimizer != nullptr ? 1 : 0,
	                       Optimizer != nullptr ? static_cast<int32>(Optimizer->GetCurrentOptimizationDistance()) : -1,
	                       Optimizer != nullptr && Optimizer->GetIsInRemoteView() ? 1 : 0, SlowestMovementTick,
	                       Unit.GetActorTickInterval());
}

void RTSNetSmoke::LogSmokeView(UWorld& World, const ARTSNetStateChannel* Channel, const bool bIsHost, const double NowSeconds)
{
	if (Channel == nullptr)
	{
		return;
	}
	const FRTSNetViewReport& Report = Channel->GetClientViewReport();
	const FRTSNetStateChannelStats& Stats = Channel->GetStats();
	if (not bIsHost)
	{
		UE_LOG(LogRTSNetSmokeSquadLines, Display,
		       TEXT("RTS_NET_SMOKE VIEW side=client lt=%.3f sent=%d x=%.1f y=%.1f z=%.1f yaw=%.2f pitch=%.2f fov=%.1f "
			       "reports=%lld"),
		       NowSeconds, Channel->GetHasClientView() ? 1 : 0, Report.Location.X, Report.Location.Y, Report.Location.Z,
		       Report.YawDegrees, Report.PitchDegrees, Report.FovDegrees, Stats.ViewReportsSent);
		return;
	}
	FRTSPlayerView ClientView;
	FRTSPlayerView HostView;
	const bool bHasViews = GetSmokeViews(World, Channel, ClientView, HostView);
	// held: the channel has a view of the client. applied: the optimizer is given it (not with -RTSNetNoClientView).
	UE_LOG(LogRTSNetSmokeSquadLines, Display,
	       TEXT("RTS_NET_SMOKE VIEW side=host lt=%.3f held=%d applied=%d age=%.3f x=%.1f y=%.1f z=%.1f yaw=%.2f pitch=%.2f "
		       "fov=%.1f accepted=%lld refused=%lld dropped=%lld clamped=%lld has_host_view=%d hx=%.1f hy=%.1f hz=%.1f"),
	       NowSeconds, Channel->GetHasClientView() ? 1 : 0, Channel->GetIsClientViewApplied() ? 1 : 0,
	       Channel->GetHasClientView() ? NowSeconds - Channel->GetClientViewSeconds() : -1.0, Report.Location.X,
	       Report.Location.Y, Report.Location.Z, Report.YawDegrees, Report.PitchDegrees, Report.FovDegrees,
	       Stats.ViewReportsAccepted, Stats.ViewReportsRefused, Stats.ViewReportsDropped, Stats.ViewReportsClamped,
	       bHasViews ? 1 : 0,
	       HostView.Location.X, HostView.Location.Y, HostView.Location.Z);
}

const ARTSNetStateChannel* RTSNetSmoke::FindSquadDriveChannel(UWorld& World, const bool bIsHost)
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

UNetConnection* RTSNetSmoke::FindJoinedConnection(const UWorld& World)
{
	const UNetDriver* const NetDriver = World.GetNetDriver();
	if (NetDriver == nullptr)
	{
		return nullptr;
	}
	for (UNetConnection* const Connection : NetDriver->ClientConnections)
	{
		if (IsValid(Connection) && IsValid(Connection->PlayerController))
		{
			return Connection;
		}
	}
	return nullptr;
}

void RTSNetSmoke::LogHostSoldierTotals(UWorld& World, const ARTSNetStateChannel* Channel, const double NowSeconds)
{
	UNetConnection* const Connection = FindJoinedConnection(World);
	int32 Total = 0;
	int32 OfTheMap = 0;
	int32 Replicating = 0;
	int32 WithChannel = 0;
	for (TActorIterator<ASquadUnit> Iterator(&World); Iterator; ++Iterator)
	{
		ASquadUnit* const Soldier = *Iterator;
		if (not IsValid(Soldier))
		{
			continue;
		}
		++Total;
		// A soldier placed in the map keeps the engine's replication: the client loaded its own copy.
		if (Soldier->IsNetStartupActor())
		{
			++OfTheMap;
			continue;
		}
		Replicating += Soldier->GetIsReplicated() || Soldier->GetRemoteRole() != ROLE_None ? 1 : 0;
		const bool bHasChannel = Connection != nullptr
			&& Connection->FindActorChannelRef(TWeakObjectPtr<AActor>(Soldier)) != nullptr;
		WithChannel += bHasChannel ? 1 : 0;
	}
	UE_LOG(LogRTSNetSmokeSquadLines, Display,
	       TEXT("RTS_NET_SMOKE SOLDIERS side=host lt=%.3f channel=%d total=%d of_the_map=%d replicating=%d with_channel=%d"),
	       NowSeconds, Channel != nullptr ? 1 : 0, Total, OfTheMap, Replicating, WithChannel);
	if (Channel == nullptr)
	{
		return;
	}
	const FRTSNetHostSquadsStats& Squads = Channel->GetHostSquads().GetStats();
	const FRTSNetHostRosterStats& Roster = Channel->GetHostSquads().GetRoster().GetStats();
	const FRTSNetMoveSendStats& Sender = Channel->GetSoldierSender().GetStats();
	const FRTSNetStateChannelStats& Stats = Channel->GetStats();
	UE_LOG(LogRTSNetSmokeSquadLines, Display,
	       TEXT("RTS_NET_SMOKE SQUADS side=host lt=%.3f squads=%d named=%d soldiers=%d sent=%d moving=%d "
		       "moving_soldier_seconds=%.2f soldier_move_bytes=%lld soldier_entries=%lld soldier_entry_bytes=%lld "
		       "soldier_batches=%lld soldier_resends=%lld soldier_teleports=%lld roster_messages=%lld roster_bytes=%lld "
		       "roster_held=%lld soldiers_refused=%lld slots_reused=%lld soldiers_hidden=%lld soldiers_shown_again=%lld "
		       "soldiers_set_up_again=%lld move_passes_held_for_roster=%lld roster_requests_answered=%lld "
		       "roster_requests_dropped=%lld roster_resets=%lld map_squads_removed=%lld roster_generation=%u "
		       "acks_of_earlier_stay=%lld carried_epoch_adds=%lld"),
	       NowSeconds, Squads.NumSquads, Squads.NumSquadsNamed, Squads.NumSoldiers, Squads.NumSoldiersSent,
	       Squads.NumMoving, Squads.MovingSoldierSeconds, Stats.SoldierMoveBytesSent, Sender.EntriesSent,
	       Sender.EntryBytesSent, Sender.BatchesSent, Sender.Resends, Squads.Teleports, Stats.RosterMessagesSent,
	       Stats.RosterBytesSent, Stats.RosterSendsHeld, Roster.SoldiersRefused, Roster.SlotsReused,
	       Squads.SoldiersHidden, Squads.SoldiersShownAgain, Squads.SoldiersSetUpAgain, Stats.MovePassesHeldForRoster,
	       Stats.RosterRequestsAnswered, Stats.RosterRequestsDropped, Roster.ResetRecords, Roster.MapSquadRemovedRecords,
	       Channel->GetHostSquads().GetRoster().GetGeneration(), Sender.EntriesAckedForEarlierStay,
	       Squads.SoldiersAddedWithCarriedEpoch);
	// Why the soldiers' entries went out: every entry sent has exactly one of the reasons.
	UE_LOG(LogRTSNetSmokeSquadLines, Display,
	       TEXT("RTS_NET_SMOKE SOLDIERWHY side=host lt=%.3f entries=%lld keyframes=%lld sent_first=%lld sent_teleport=%lld "
		       "sent_position=%lld sent_yaw=%lld sent_stopped=%lld sent_running_out=%lld sent_resend_standing=%lld "
		       "sent_resend_moving=%lld not_writable=%lld"),
	       NowSeconds, Sender.EntriesSent, Sender.KeyframesSent, Sender.SentFirst, Sender.SentTeleport, Sender.SentPosition,
	       Sender.SentYaw, Sender.SentStopped, Sender.SentRunningOut, Sender.SentResendStanding, Sender.SentResendMoving,
	       Sender.EntriesNotWritable);
}

uint32 RTSNetSmoke::LogHostSquad(const ARTSNetStateChannel& Channel, const ASquadController& Squad, const double NowSeconds)
{
	const uint32 SquadId = Channel.GetHostSquads().FindSquadId(&Squad);
	if (SquadId == 0)
	{
		return 0;
	}
	UE_LOG(LogRTSNetSmokeSquadLines, Display, TEXT("RTS_NET_SMOKE SQUAD side=host lt=%.3f squad=%u mask=%u soldiers=%d"),
	       NowSeconds, SquadId, Channel.GetHostSquads().GetRoster().GetLiveMask(SquadId), Squad.GetSquadUnitsCount());
	return SquadId;
}

void RTSNetSmoke::LogHostSquadTracks(UWorld& World, const ARTSNetStateChannel& Channel, const ASquadController& Squad,
                                     const double NowSeconds)
{
	FRTSPlayerView ClientView;
	FRTSPlayerView HostView;
	const bool bHasViews = GetSmokeViews(World, &Channel, ClientView, HostView);
	// The time the channel stamped this frame's keyframes with; before it sends movement there is none.
	if (Channel.GetFrameHostSeconds() <= 0.0)
	{
		return;
	}
	for (const ASquadUnit* const Soldier : Squad.GetSquadUnitsForNetRoster())
	{
		FRTSNetSquadSlotId SlotId;
		bool bIsSent = false;
		if (not IsValid(Soldier) || not Channel.GetHostSquads().FindSlotOfSoldier(Soldier, SlotId, bIsSent))
		{
			continue;
		}
		const FVector Location = Soldier->GetActorLocation();
		// A soldier out of view moves in steps: step_t is the host time its place was last new, fx fy fz where
		// the sender was told it is in between (FRTSNetSteppedMotion). x y z is where the actor really is.
		// cv hv: whether the optimizer takes the soldier to be in the client's view (the cone to its screen's
		// corners, or close to the camera) and in the host's own (its cone, or close to the camera).
		// level: the soldier's optimization level, which follows the
		// host's camera alone (1 in view, 2 out of view close, 3 out of view far; 0 not set). rv: whether the
		// optimizer found the soldier in a client's view at its last pass.
		double LastTickHostSeconds = Channel.GetFrameHostSeconds();
		FVector FedPosition = Location;
		const bool bWasRead = Channel.GetHostSquads().FindLastReadOfSoldier(Soldier, LastTickHostSeconds, FedPosition);
		const UCharacterMovementComponent* const Movement = Soldier->GetCharacterMovement();
		// vx vy: the velocity the soldier reports, which only changes when its movement ticks.
		const FVector Velocity = Soldier->GetVelocity();
		const URTSOptimizer* const Optimizer = Soldier->FindComponentByClass<URTSOptimizer>();
		const int32 Level = Optimizer != nullptr ? static_cast<int32>(Optimizer->GetCurrentOptimizationDistance()) : -1;
		UE_LOG(LogRTSNetSmokeSquadLines, Display,
		       TEXT("RTS_NET_SMOKE TRACK side=host lt=%.3f t=%.4f channel=1 key=Q:%u:%d x=%.1f y=%.1f z=%.1f yaw=%.2f "
			       "spd=%.1f sent=%d read=%d step_t=%.4f fx=%.1f fy=%.1f fz=%.1f tick=%.2f vx=%.1f vy=%.1f views=%d "
			       "cv=%d hv=%d level=%d rv=%d"),
		       NowSeconds, Channel.GetFrameHostSeconds(), SlotId.SquadId, static_cast<int32>(SlotId.Slot), Location.X,
		       Location.Y, Location.Z, Soldier->GetActorRotation().Yaw, Soldier->GetVelocity().Size(), bIsSent ? 1 : 0,
		       bWasRead ? 1 : 0, LastTickHostSeconds, FedPosition.X, FedPosition.Y, FedPosition.Z,
		       Movement != nullptr ? Movement->GetComponentTickInterval() : 0.f, Velocity.X, Velocity.Y,
		       bHasViews ? 1 : 0, bHasViews && RTSNetSmokeSquadLinesPrivate::GetIsInClientView(World, ClientView, Location) ? 1 : 0,
		       bHasViews && GetIsSeenByView(HostView, Location) ? 1 : 0, Level,
		       Optimizer != nullptr && Optimizer->GetIsInRemoteView() ? 1 : 0);
	}
}

void RTSNetSmoke::LogClientSquads(UWorld& World, const ARTSNetStateChannel& Channel, const double NowSeconds)
{
	using namespace RTSNetSmokeSquadLinesPrivate;
	const FRTSNetClientSquads& ClientSquads = Channel.GetClientSquads();
	const FClientSoldierCounts Counts = CountClientSoldiers(World, ClientSquads);
	const FRTSNetClientSquadsStats& Stats = ClientSquads.GetStats();
	const FRTSNetClientSoldierTableStats& Table = ClientSquads.GetTable().GetStats();
	const FRTSNetHeldSoldierBatchesStats& Held = ClientSquads.GetHeldBatches().GetStats();
	UE_LOG(LogRTSNetSmokeSquadLines, Display,
	       TEXT("RTS_NET_SMOKE SOLDIERS side=client lt=%.3f channel=1 total=%d of_the_map=%d puppets=%d from_engine=%d "
		       "death_bodies=%d spawned_by_itself=%d slots=%d built=%lld removed=%lld build_failed=%lld classes_not_found=%lld "
		       "wait_squad=%d wait_class=%d wait_keyframe=%d roster_read=%lld roster_refused=%lld "
		       "batches_unknown_slot=%lld batches_unreadable=%lld soldier_batches_not_acked=%lld squad_lines_cut=%d "
		       "hidden=%d build_ms=%.1f build_ms_worst_frame=%.2f roster_resets=%lld roster_requests=%lld "
		       "map_squads_removed=%lld selectable=%d hidden_selectable=%d roster_generation=%u "
		       "batches_ahead_of_roster=%lld entries_of_earlier_roster=%lld held_batches_read=%lld held_now=%d "
		       "held_total=%lld held_expired=%lld held_pushed_out=%lld held_refused=%lld batches_too_short=%lld "
		       "batches_trailing_bytes=%lld unknown_squads_of_last_batch=%d"),
	       NowSeconds, Counts.Total, Counts.OfTheMap, Counts.Puppets, Counts.FromEngine,
	       Counts.DeathBodies, Counts.Total - Counts.OfTheMap - Counts.Puppets - Counts.FromEngine - Counts.DeathBodies,
	       ClientSquads.GetTable().Num(),
	       Stats.PuppetsBuilt, Stats.PuppetsRemoved, Stats.PuppetBuildsFailed, Stats.ClassesNotFound,
	       Stats.NumWaitingForSquad, Stats.NumWaitingForClass, Stats.NumWaitingForKeyframe, Stats.RosterMessagesRead,
	       Stats.RosterMessagesRefused, Table.BatchesWithUnknownSlot, Table.BatchesUnreadable,
	       Channel.GetStats().SoldierBatchesNotAcked,
	       FMath::Max(0, ClientSquads.GetRoster().GetSquads().Num() - MaxClientSquadLines), Stats.NumHidden,
	       Stats.PuppetBuildSeconds * MillisecondsPerSecond, Stats.MaxPuppetBuildSecondsInFrame * MillisecondsPerSecond,
	       Stats.RosterResets, Stats.RosterRequestsSent, Stats.MapSquadsRemoved, Counts.PuppetsSelectable,
	       Counts.HiddenPuppetsSelectable, ClientSquads.GetRosterGeneration(), Table.BatchesAheadOfRoster,
	       Table.EntriesOfEarlierRoster, Stats.HeldBatchesRead, ClientSquads.GetHeldBatches().Num(), Held.Held,
	       Held.Expired, Held.PushedOut, Held.Refused, Stats.MoveBatchesTooShort, Table.BatchesWithTrailingBytes,
	       ClientSquads.GetTable().GetUnknownSquadIdsOfLastBatch().Num());
	int32 NumLines = 0;
	for (const uint32 SquadId : GetSquadIdsNewestSpawnedFirst(ClientSquads.GetRoster()))
	{
		if (++NumLines > MaxClientSquadLines)
		{
			break;
		}
		const FRTSNetRosterSquadState& SquadState = ClientSquads.GetRoster().GetSquads()[SquadId];
		const ASquadController* const Actor = ClientSquads.FindSquadActor(SquadId);
		UE_LOG(LogRTSNetSmokeSquadLines, Display,
		       TEXT("RTS_NET_SMOKE SQUAD side=client lt=%.3f squad=%u mask=%u puppets=%d has_actor=%d held=%d "
			       "of_the_map=%d owner=%d hidden=%u"),
		       NowSeconds, SquadId, SquadState.LiveMask, CountPuppetsOfSquad(ClientSquads.GetTable(), SquadId),
		       Actor != nullptr ? 1 : 0, Actor != nullptr ? Actor->GetSquadUnitsCount() : -1,
		       SquadState.Key.bIsMapName ? 1 : 0, static_cast<int32>(SquadState.OwningPlayer), SquadState.HiddenMask);
	}
}

void RTSNetSmoke::LogClientSquadTracks(const ARTSNetStateChannel& Channel, const double NowSeconds)
{
	using namespace RTSNetSmokeSquadLinesPrivate;
	const FRTSNetClientSquads& ClientSquads = Channel.GetClientSquads();
	const bool bHasRenderTime = ClientSquads.GetHasRenderTime();
	const double RenderHostSeconds = bHasRenderTime ? ClientSquads.GetRenderHostSeconds() : -1.0;
	int32 NumLines = 0;
	for (int32 SoldierIndex = 0; SoldierIndex < ClientSquads.GetTable().Num(); ++SoldierIndex)
	{
		const FRTSNetClientSoldier& Soldier = ClientSquads.GetTable().GetSoldier(SoldierIndex);
		const AActor* const Puppet = Cast<AActor>(Soldier.Puppet.Get());
		const FRTSNetRosterSquadState* const SquadState = ClientSquads.GetRoster().FindSquad(Soldier.SlotId.SquadId);
		// Only soldiers of squads spawned during the match: a drive judges those, and a map can hold hundreds
		// of others.
		const bool bIsOfSpawnedSquad = SquadState != nullptr && not SquadState->Key.bIsMapName;
		if (not IsValid(Puppet) || not bIsOfSpawnedSquad)
		{
			continue;
		}
		if (++NumLines > MaxClientTrackLines)
		{
			UE_LOG(LogRTSNetSmokeSquadLines, Display, TEXT("RTS_NET_SMOKE SQUADTRACKS side=client lt=%.3f cut=1 limit=%d"),
			       NowSeconds, MaxClientTrackLines);
			return;
		}
		const FVector Location = Puppet->GetActorLocation();
		const ASquadUnit* const PuppetSoldier = Cast<ASquadUnit>(Puppet);
		UE_LOG(LogRTSNetSmokeSquadLines, Display,
		       TEXT("RTS_NET_SMOKE TRACK side=client lt=%.3f t=%.4f has_t=%d key=Q:%u:%d x=%.1f y=%.1f z=%.1f yaw=%.2f "
			       "spd=%.1f driven=%d keyframes=%d selectable=%d epoch=%d hidden=%d entry_t=%.4f"),
		       NowSeconds, RenderHostSeconds, bHasRenderTime ? 1 : 0, Soldier.SlotId.SquadId,
		       static_cast<int32>(Soldier.SlotId.Slot), Location.X, Location.Y, Location.Z, Puppet->GetActorRotation().Yaw,
		       Puppet->GetVelocity().Size(), Soldier.bHasDrawn ? 1 : 0, Soldier.Timeline.GetNumKeyframes(),
		       PuppetSoldier != nullptr && GetIsSelectable(*PuppetSoldier) ? 1 : 0,
		       static_cast<int32>(Soldier.Timeline.GetLastEpoch()), Puppet->IsHidden() ? 1 : 0,
		       Soldier.SmokeEntryTimes.IsEmpty() || Soldier.SmokeEntryTimes[0] > RenderHostSeconds
			       ? -1.0 : Soldier.SmokeEntryTimes[0]);
	}
}

#endif // RTS_WITH_MAP_TESTS
