// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Game/Net/Smoke/RTSNetSmokeFight.h"
#include "RTS_Survival/Game/Net/Smoke/PlayCheck/RTSTextPlayCheck.h"
#include "RTS_Survival/Game/Net/Smoke/RTSNetFightPose.h"
#include "RTS_Survival/Units/RTSDeathType/RTSDeathType.h"
#include "RTS_Survival/Environment/DestructableEnvActor/DestructableEnvActor.h"

#include "RTS_Survival/Game/Net/State/RTSNetStateChannel.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Crc.h"
#include "RTS_Survival/Weapons/Net/WeaponPlayers.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"

namespace RTSNetFightClock
{
	double Stamp = 0.;
	constexpr double StandSeconds = 100.;
}

double FRTSNetSmokeFight::RenderStamp()
{
	return RTSNetFightClock::Stamp;
}

bool FRTSNetSmokeFight::CeaseFire()
{
	// Stop new triggers, never a projectile already in flight, its impact or a resend.
	#if RTS_WITH_MAP_TESTS
	if (bLoadCease)
	{
		return true;
	}
#endif
	return Enabled() && RenderStamp() >= RTSNetFightClock::StandSeconds;
}

bool FRTSNetSmokeFight::Enabled()
{
#if RTS_WITH_MAP_TESTS
	static const bool bFight = FParse::Param(FCommandLine::Get(), TEXT("NetSmokeDriveFight"));
	return bFight;
#else
	return false;
#endif
}

void FRTSNetSmokeFight::RegisterCounter(const UWorld* World, const FName Name)
{
#if RTS_WITH_MAP_TESTS
	if (not Enabled() || not World)
	{
		return;
	}
	static TMap<FName, TWeakObjectPtr<const UWorld>> Sources;
	auto& Previous = Sources.FindOrAdd(Name);
	if (Previous.Get() == World)
	{
		return;
	}
	Previous = World;
	Counter(Name, 0);
#endif
}

void FRTSNetSmokeFight::Counter(const FName Name, const int32 Delta)
{
	if (Enabled())
	{
		UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE FIGHT_COUNT name=%s delta=%d"), *Name.ToString(), Delta);
	}
}

void FRTSNetSmokeFight::BurstDrop(const FRTSNetEvent& Value, const TCHAR* Reason)
{
#if RTS_WITH_MAP_TESTS
	if (Value.Type == ERTSNetEventType::BehaviourFeedback && URTSTextPlayCheck::IsRequested())
	{
		UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE TEXT_DROP key=%llu stamp=%u reason=%s"),
			Value.Address.Key(), Value.StampMs, Reason);
	}
#endif
	if (Value.Type == ERTSNetEventType::TraceBurst && not (Value.Body[0] & RTSNetBurst::Stop) && Enabled())
	{
		UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE FIGHT_BURST_DROP key=%llu stamp=%u reason=%s"),
			Value.Address.Key(), Value.StampMs, Reason);
	}
}

void FRTSNetSmokeFight::Event(const FRTSNetEvent& Value, const float Late)
{
#if RTS_WITH_MAP_TESTS
	ScenarioEvent(Value);
	if (LoadDrive() && (Value.Type == ERTSNetEventType::ShellLaunch
		|| (Value.Type == ERTSNetEventType::TraceBurst && not (Value.Body[0] & RTSNetBurst::Stop))))
	{
		LoadShooters.Add(Value.Address);
	}
#endif
	if (Enabled() && Value.Type == ERTSNetEventType::TraceBurst && (Value.Body[0] & RTSNetBurst::Stop))
	{
		UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE FIGHT_CANCEL key=%llu stamp=%u"), Value.Address.Key(), Value.StampMs);
		return;
	}
	if (Enabled() && (Value.IsAssured() || Value.Type == ERTSNetEventType::TraceBurst))
	{
		const bool bShot = Value.Type == ERTSNetEventType::ShellLaunch || Value.Type == ERTSNetEventType::ShellImpact
			|| Value.Type == ERTSNetEventType::GrenadeThrow;
		const uint32 Shot = bShot ? uint32(Value.Body[0]) | (uint32(Value.Body[1]) << 8) : 0;
		UE_LOG(LogTemp, Display,
			TEXT("RTS_NET_SMOKE FIGHT_EVENT type=%d key=%llu seq=%u stamp=%u late=%.5f crc=%u saturated=%d anchor=%d shot=%u course=%d"),
			int32(Value.Type), Value.Address.Key(), uint32(Value.Sequence), Value.StampMs, Late,
			FCrc::MemCrc32(Value.Body, Value.Size), int32(Value.bSaturatedAge),
			Value.Type == ERTSNetEventType::TraceBurst && RTSNetBurst::HasOrigin(Value.Address.Kind, Value.Body[0]) ? 1 : 0, Shot,
			int32(Value.Type == ERTSNetEventType::ShellLaunch && Value.Body[2] == RTSWeaponReplay::CourseFlag));
	}
}

#if RTS_WITH_MAP_TESTS

#include "RTS_Survival/Game/Net/Smoke/RTSNetSmokeScalePlan.h"
#include "RTS_Survival/Game/Net/Smoke/RTSNetSmokeClientTracks.h"
#include "RTS_Survival/Game/Net/Smoke/RTSNetSmokeSquadLines.h"
#include "Engine/NetConnection.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "RTS_Survival/Game/Net/State/RTSNetHostPawnRegistry.h"
#include "RTS_Survival/Game/Net/State/RTSNetMatchBootstrap.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"

namespace RTSNetFightPrivate
{
	constexpr double Away = 60;
	constexpr double Return = 90;
	constexpr double End = 120;
	constexpr double SampleInterval = 1;
	constexpr double AttackInterval = 6;
	constexpr double ZoomAwayCm = 60000;

	constexpr uint32 SettleMs = 3000;
	constexpr int32 MaxFollowUps = 3;
	constexpr int32 SampleStride = 10;
	struct FFollowUp
	{
		uint64 Key;
		uint32 DueMs;
		uint8 Sample;
	};

	struct FRun
	{
		TWeakObjectPtr<UWorld> World;
		TArray<FFollowUp> FollowUps;
		double Last = -1;
		double PreviousFrame = 0;
		TArray<float> FrameTimes;
		double PresentationSeconds = 0;
		int64 PresentationFrames = 0;
		FVector Camera = FVector::ZeroVector;
		int32 Phase = -1;
		bool bDroveBreak = false;
		bool bSampledReturn = false;
		bool bSampledSettled = false;
		bool bSampledEnd = false;
	};
	FRun Run;

	void Camera(UWorld& World, const double Time, const double Render)
	{
		auto* const Controller = World.GetFirstPlayerController();
		auto* const Pawn = IsValid(Controller) ? Controller->GetPawnOrSpectator() : nullptr;
		if (not Pawn || Run.Camera.IsZero())
		{
			return;
		}
		const int32 Phase = Time < Away ? 0 : (Time < Return ? 1 : 2);
		FVector Location = Run.Camera;
		if (Phase == 1)
		{
			Location.X += Location.X > 0 ? -ZoomAwayCm : ZoomAwayCm;
		}
		if (not Pawn->GetActorLocation().Equals(Location))
		{
			Pawn->SetActorLocation(Location, false, nullptr, ETeleportType::TeleportPhysics);
		}
		if (Run.Phase != Phase)
		{
			Run.Phase = Phase;
			UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE FIGHT_VIEW phase=%d t=%.3f render=%.3f"), Phase, Time, Render);
		}
	}

	AActor* TargetOf(const FRTSNetSmokeScaleUnit& Unit)
	{
		AActor* const Actor = Unit.Actor.Get();
		const ASquadController* const Squad = Cast<ASquadController>(Actor);
		if (not Squad)
		{
			return Actor && Actor->IsUnitAlive() ? Actor : nullptr;
		}
		const auto& Roster = Squad->GetSquadUnitsForNetRoster();
		for (ASquadUnit* const Soldier : Roster)
		{
			if (IsValid(Soldier) && Soldier->IsUnitAlive())
			{
				return Soldier;
			}
		}
		return nullptr;
	}

	bool Order(const FRTSNetSmokeScaleUnit& Unit, const TArray<FRTSNetSmokeScaleUnit>& Units)
	{
		auto* const Commands = Cast<ICommands>(Unit.Actor.Get());
		const auto* const Source = TargetOf(Unit);
		if (not Commands || not Source)
		{
			return false;
		}
		AActor* Best = nullptr;
		double Distance = MAX_dbl;
		for (const auto& Other : Units)
		{
			AActor* const Target = Other.OwningPlayer != Unit.OwningPlayer ? TargetOf(Other) : nullptr;
			if (not Target)
			{
				continue;
			}
			const double Range = FVector::DistSquared2D(Target->GetActorLocation(), Source->GetActorLocation());
			if (Range < Distance)
			{
				Best = Target;
				Distance = Range;
			}
		}
		return Best && Commands->AttackActor(Best, true) == ECommandQueueError::NoError;
	}

	void Totals(UWorld& World, const ARTSNetStateChannel& Channel, const double Time)
	{
		const auto* const Connection = RTSNetSmoke::FindJoinedConnection(World);
		const auto& Stats = Channel.GetStats();
		const auto& Costs = Channel.GetHostCost();
		const auto& Events = Channel.GetEventStats();
		FString Bytes;
		for (const int64 Count : Events.Bytes)
		{
			Bytes += FString::Printf(TEXT("%lld,"), Count);
		}
		FString Entries;
		for (const int64 Count : Events.Entries)
		{
			Entries += FString::Printf(TEXT("%lld,"), Count);
		}
		if (not Run.FrameTimes.IsEmpty())
		{
			FString Times;
			for (const float Duration : Run.FrameTimes)
			{
				Times += FString::Printf(TEXT("%.3f,"), Duration);
			}
			UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE FIGHT_FRAMES t=%.3f ms=%s"), Time, *Times);
			Run.FrameTimes.Reset();
		}
		const auto* const Ledger = FRTSNetDeathLedger::Get(&World);
		const double Frames = FMath::Max<int64>(1, Costs.Tick.GetNumTotal());
		UE_LOG(LogTemp, Display,
			TEXT("RTS_NET_SMOKE FIGHT_TOTAL t=%.3f stamp=%.3f wire=%lld move=%lld m2=%lld types=%s entries=%s playback=2 impact_trace=1 frames=%.0f events_ms=%.6f total_ms=%.6f waiting=%d held=%d batch=%lld roster=%lld world=%lld objects=%lld cease=%d copy_bytes=%lld poll_ms=%.6f units_ms=%.6f squads_ms=%.6f aim_closed=%d unresolved=%lld stalled_states=%lld presentation_frames=%lld presentation_ms=%.6f post_move_ms=%.6f copy_ms=%.6f resends=%lld queues=%s"),
			Time, Channel.GetFrameHostSeconds(), Connection ? int64(Connection->OutTotalBytes) : int64(-1),
			Stats.MoveBytesSent + Stats.SoldierMoveBytesSent, Events.BudgetBytes + Channel.GetHostWorldRecords().GetStats().ObjectBytes,
			*Bytes, *Entries, Frames, Costs.Events.GetTotalSeconds() * 1000 / Frames, Costs.Tick.GetTotalSeconds() * 1000 / Frames,
			Channel.FightWaiting(), Ledger ? Ledger->Waiting() : -1, Stats.BytesSent,
			Stats.RosterBytesSent, Stats.WorldBytesSent, Channel.GetHostWorldRecords().GetStats().ObjectBytes,
			FRTSNetSmokeFight::CeaseFire() ? 1 : 0, Events.BurstCopyBytes, Events.PollSeconds * 1000 / Frames,
			Events.UnitSeconds * 1000 / Frames, Events.SquadSeconds * 1000 / Frames,
			Channel.FightMountsClosed() ? 1 : 0, Channel.FightUnresolved(), Channel.FightStalledStates(),
			Run.PresentationFrames, Run.PresentationSeconds * 1000. / FMath::Max<int64>(1, Run.PresentationFrames),
			Events.PostMovementSeconds * 1000 / Frames, Events.CopySeconds * 1000 / Frames, Events.Resends,
			*Channel.FightPendingDetail());
	}

	FString Read(const AActor& Actor, const ERTSNetLookField Field)
	{
		const auto Handlers = FRTSNetLookFields::Get(Field);
		uint8 Bytes[FRTSNetEvent::Capacity];
		for (const auto& Handler : Handlers)
		{
			const int32 Size = Handler.Read ? Handler.Read(Actor, uint8(Field), MakeArrayView(Bytes)) : 0;
			if (Size > 0 && Size <= FRTSNetEvent::Capacity)
			{
				return BytesToHex(Bytes, Size);
			}
		}
		return TEXT("-");
	}

	void Unit(const AActor& Actor, const FRTSNetAddress Address, const int32 Sample,
		const bool bClientSoldier = false)
	{
		const auto Reader = FRTSNetSoldierStateFns::Get().Read;
		uint8 State[5];
		const int32 Size = Reader && Address.Kind == ERTSNetAddressKind::Soldier ? Reader(Actor, 0, MakeArrayView(State)) : 0;
		const FString Bits = Size > 0 && Size <= UE_ARRAY_COUNT(State) ? BytesToHex(State, Size) : TEXT("-");
		const auto* const Soldier = Cast<ASquadUnit>(&Actor);
		const bool bReceived = Soldier && bClientSoldier && Soldier->NetCopy_LastCombatState().bReceived;
		const int32 AppliedSize = bReceived ? Soldier->NetCopy_LastCombatState().Pack(State) : 0;
		const FString Applied = AppliedSize ? BytesToHex(State, AppliedSize) : TEXT("-");
		if (bReceived && Soldier->NetCopy_LastCombatState().ReloadTicks)
		{
			const auto& Order = Soldier->NetCopy_LastCombatState();
			const double Now = Actor.GetWorld()->GetTimeSeconds();
			UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE RELOAD_CLOCK sample=%d key=%llu stamp_ms=%u age_s=%.6f left_s=%.6f"),
				Sample, Address.Key(), Order.StampMs, Now - Order.SampleSeconds, Order.ReloadEnd() - Now);
		}
		UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE FIGHT_UNIT sample=%d key=%llu hp=%s level=%s modules=%s combat=%s applied=%s sample_t=%.6f%s"),
			Sample, Address.Key(), *Read(Actor, ERTSNetLookField::Health), *Read(Actor, ERTSNetLookField::Level),
			*Read(Actor, ERTSNetLookField::Modules), *Bits, *Applied, FRTSNetSmokeFight::RenderStamp(),
			Soldier ? *RTSNetFightPose::Describe(*Soldier) : TEXT(""));
	}

	void Wreck(const AActor& Actor, const uint32 Id)
	{
		const auto* const Ledger = FRTSNetDeathLedger::Get(Actor.GetWorld());
		const auto Block = Ledger ? Ledger->Dressing.FindRef(FObjectKey(&Actor)) : FRTSNetDressingBlock();
		UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE FIGHT_WRECK id=%u variant=%d seed=%d flags=%d yaw=%d hidden=%d"),
			Id, int32(Block.Variant), int32(Block.Seed), int32(Block.Flags), int32(Block.Yaw), Actor.IsHidden() ? 1 : 0);
	}

	void HostSoldier(ARTSNetStateChannel& Channel, const ASquadUnit& Soldier, const FRTSNetAddress Address,
		const int32 Sample)
	{
		Unit(Soldier, Address, Sample);
		const int32 Attempt = Sample < SampleStride ? 0 : Sample % SampleStride;
		const uint32 DueMs = RTSNetFightPose::LastChangeMs(Address.Key()) + SettleMs;
		if (Sample == 1 || Attempt >= MaxFollowUps || DueMs <= FRTSNetSmokeFight::RenderStamp() * 1000.)
		{
			return;
		}
		const uint8 Next = uint8(Sample < SampleStride ? Sample * SampleStride + 1 : Sample + 1);
		Run.FollowUps.Add(FFollowUp{Address.Key(), DueMs, Next});
		Channel.ClientFightPoseCheck(Address.Key(), DueMs, Next);
		UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE FIGHT_FOLLOW key=%llu sample=%d due_ms=%u"),
			Address.Key(), int32(Next), DueMs);
	}

	void Snapshot(UWorld& World, ARTSNetStateChannel& Channel, const int32 Sample, const uint64 OnlyKey = 0)
	{
		for (TActorIterator<APawn> Iterator(&World); not OnlyKey && Iterator; ++Iterator)
		{
			if (Iterator->IsUnitAlive() && FRTSNetHostPawnRegistry::GetIsUnitPawn(**Iterator))
			{
				Unit(**Iterator, {RTSNetSmoke::GetNetIdOfActor(World, **Iterator), ERTSNetAddressKind::Pawn}, Sample);
			}
		}
		if (Channel.GetIsHostSide())
		{
			for (TActorIterator<ASquadUnit> Iterator(&World); Iterator; ++Iterator)
			{
				const auto Address = Channel.EventAddress(**Iterator);
				if (Iterator->IsUnitAlive() && Address.Kind == ERTSNetAddressKind::Soldier && Address.Id
					&& (not OnlyKey || OnlyKey == Address.Key()))
				{
					HostSoldier(Channel, **Iterator, Address, Sample);
				}
			}
			return;
		}
		const auto& Table = Channel.GetClientSquads().GetTable();
		for (int32 Index = 0; Index < Table.Num(); ++Index)
		{
			const auto& Row = Table.GetSoldier(Index);
			const FRTSNetAddress Address{Row.SlotId.ToUnitId().Value, ERTSNetAddressKind::Soldier};
			if (OnlyKey && OnlyKey != Address.Key())
			{
				continue;
			}
			if (auto* const Puppet = Cast<AActor>(Row.Puppet.Get()); Puppet && Puppet->IsUnitAlive())
			{
				Unit(*Puppet, Address, Sample, true);
			}
		}
	}

	void DriveBreak(UWorld& World)
	{
		// Exercise a real map death while the listener is away. Never substitute a runtime wreck.
		for (TActorIterator<ADestructableEnvActor> Iterator(&World); Iterator; ++Iterator)
		{
			const uint32 Id = FRTSNetMapIds::Find(**Iterator);
			if (not Id || not Iterator->IsUnitAlive() || Iterator->IsHidden())
			{
				continue;
			}
			const FRTSNetAddress Address{Id, ERTSNetAddressKind::Map};
			UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE FIGHT_BREAK key=%llu"), Address.Key());
			Iterator->TriggerDestroyActor(ERTSDeathType::Kinetic);
			return;
		}
		UE_LOG(LogTemp, Error, TEXT("RTS_NET_SMOKE FIGHT_BREAK key=0"));
	}

	void Wrecks(UWorld& World, const ARTSNetStateChannel& Channel)
	{
		if (const auto* const Runtime = FRTSNetHostRuntimeActors::Find(&World))
		{
			Runtime->ForEachTracked([](const AActor& Actor, const uint32 Id, const ERTSNetRuntimeActorKind Kind)
			{
				if (Kind == ERTSNetRuntimeActorKind::Remnant)
				{
					Wreck(Actor, Id);
				}
			});
			return;
		}
		Channel.GetClientWorld().GetRuntimeActors().ForEachCopy([](const AActor& Actor, const uint32 Id,
			const ERTSNetRuntimeActorKind Kind, const FRTSNetRuntimeActorState&)
		{
			if (Kind == ERTSNetRuntimeActorKind::Remnant)
			{
				Wreck(Actor, Id);
			}
		});
	}

	void SampleFight(UWorld& World, ARTSNetStateChannel& Channel, const double Time)
	{
		for (int32 Index = Run.FollowUps.Num() - 1; Index >= 0; --Index)
		{
			const FFollowUp Check = Run.FollowUps[Index];
			if (Time * 1000. < Check.DueMs)
			{
				continue;
			}
			Run.FollowUps.RemoveAtSwap(Index);
			Snapshot(World, Channel, Check.Sample, Check.Key);
		}
		if (not Run.bSampledReturn && Time >= Return)
		{
			Run.bSampledReturn = true;
			Snapshot(World, Channel, 1);
		}
		constexpr double SettleSeconds = 5.;
		if (not Run.bSampledSettled && Time >= RTSNetFightClock::StandSeconds + SettleSeconds)
		{
			Run.bSampledSettled = true;
			Snapshot(World, Channel, 3);
		}
		if (not Run.bSampledEnd && Time >= End - SampleInterval)
		{
			Run.bSampledEnd = true;
			Snapshot(World, Channel, 2);
			Wrecks(World, Channel);
		}
		// Include publications through the client render frame crossing the end sample.
		if (RTSNetFightPose::bTracing && Time >= End + MaxFollowUps * SettleMs / 1000.)
		{
			if (Channel.GetIsHostSide())
			{
				RTSNetFightPose::DumpHistory();
				UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE FIGHT_HISTORY through=%.6f"), Time);
			}
			RTSNetFightPose::bTracing = false;
		}
	}
}

namespace RTSNetFightPrivate
{
	// Track successful builds independently of movement, visibility and the first applied order.
	TWeakObjectPtr<const UWorld> PuppetWorld;
	TSet<uint64> BuiltSlots;

	void Receipt(const TCHAR* Tag, const FRTSNetEvent& Event)
	{
		UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE %s type=%d key=%llu seq=%u stamp=%u crc=%u"),
			Tag, int32(Event.Type), Event.Address.Key(), uint32(Event.Sequence), Event.StampMs,
			FCrc::MemCrc32(Event.Body, Event.Size));
	}
}

void FRTSNetSmokeFight::PuppetBuilt(const UWorld& World, const uint64 UnitId)
{
	using namespace RTSNetFightPrivate;
	if (not Enabled())
	{
		return;
	}
	if (PuppetWorld.Get() != &World)
	{
		PuppetWorld = &World;
		BuiltSlots.Reset();
	}
	BuiltSlots.Add(UnitId);
}

void FRTSNetSmokeFight::AbsentDeath(const UWorld& World, const FRTSNetEvent& Value)
{
	using namespace RTSNetFightPrivate;
	if (Enabled() && (PuppetWorld.Get() != &World || not BuiltSlots.Contains(Value.Address.Id)))
	{
		Receipt(TEXT("FIGHT_NEVER_BUILT"), Value);
	}
}

bool FRTSNetSmokeFight::LoadDrive()
{
	static const bool bLoad = FParse::Param(FCommandLine::Get(), TEXT("NetSmokeCoopLoad"));
	return bLoad;
}

void FRTSNetSmokeFight::LoadTotals(UWorld& World, ARTSNetStateChannel& Channel, const double Time, const int32 Sample)
{
	RTSNetFightClock::Stamp = Time;
	if (Sample)
	{
		RTSNetFightPrivate::Snapshot(World, Channel, Sample);
	}
	RTSNetFightPrivate::Totals(World, Channel, Time);
}

void FRTSNetSmokeFight::PresentationFrame(const double Seconds)
{
	auto& Run = RTSNetFightPrivate::Run;
	Run.PresentationSeconds += Seconds;
	++Run.PresentationFrames;
}

void FRTSNetSmokeFight::Admitted(const FRTSNetEvent& Value)
{
	if (Enabled() && Value.IsAssured())
	{
		RTSNetFightPrivate::Receipt(TEXT("FIGHT_ADMITTED"), Value);
	}
}

void FRTSNetSmokeFight::ScenarioEvent(const FRTSNetEvent& Value)
{
	static const bool bRequested = FParse::Param(FCommandLine::Get(), TEXT("NetSmokeDriveEvDeathsStates"));
	if (not bRequested || (Value.Type != ERTSNetEventType::Look && Value.Type != ERTSNetEventType::Death))
	{
		return;
	}
	const int32 Field = Value.Type == ERTSNetEventType::Death ? INDEX_NONE : Value.SubKey();
	UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE EV_STATE key=%llu field=%d data=%s"),
		Value.Address.Key(), Field, *BytesToHex(Value.Body, Value.Size));
}

void FRTSNetSmokeFight::StandaloneSample(UWorld& World, const double Elapsed)
{
	using namespace RTSNetFightPrivate;
	if (Run.World.Get() != &World)
	{
		Run = FRun();
		Run.World = &World;
	}
	if (Elapsed - Run.Last < SampleInterval)
	{
		return;
	}
	Run.Last = Elapsed;
	auto* const Game = World.GetGameInstance();
	auto* const Boot = Game ? Game->GetSubsystem<URTSNetMatchBootstrap>() : nullptr;
	if (not Boot)
	{
		return;
	}
	const auto& Map = Boot->MapIds;
	const auto& Ledger = Boot->Deaths;
	const SIZE_T Storage = Boot->GetHostEvents().M_Channels.GetAllocatedSize()
		+ Boot->Objects.M_Snapshots.GetAllocatedSize() + Map.M_Ids.GetAllocatedSize()
		+ Map.M_Proxies.GetAllocatedSize() + Map.M_ProxyNames.GetAllocatedSize() + Map.M_ProxySlots.GetAllocatedSize()
		+ Map.M_NextOrdinal.GetAllocatedSize() + Map.M_SplineKeys.GetAllocatedSize()
		+ Map.Actors.GetAllocatedSize() + Map.PollIds.GetAllocatedSize()
		+ Ledger.Playing.GetAllocatedSize() + Ledger.Stopped.GetAllocatedSize()
		+ Ledger.Dressing.GetAllocatedSize() + Ledger.ShowAfter.GetAllocatedSize()
		+ Ledger.Departed.GetAllocatedSize() + Ledger.Expected.GetAllocatedSize()
		+ Ledger.M_Played.GetAllocatedSize() + Ledger.M_Hidden.GetAllocatedSize();
	UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE FIGHT_SP t=%.3f storage=%llu channel=%d"),
		Elapsed, uint64(Storage), TActorIterator<ARTSNetStateChannel>(&World) ? 1 : 0);
}

void FRTSNetSmokeFight::Watch(const FVector& Location)
{
	RTSNetFightPrivate::Run.Camera = Location;
}

void FRTSNetSmokeFight::Attack(FRTSNetSmokeScalePlan& Plan, const double Now, double& LastAttack)
{
	using namespace RTSNetFightPrivate;
	if (CeaseFire() || Now - LastAttack < AttackInterval || not Plan.Units.IsValid())
	{
		return;
	}
	if (LastAttack == 0)
	{
		FRTSPlayers::SetPlayerTeam(RTSPlayers::HumanPlayer, RTSPlayers::HumanPlayer);
		FRTSPlayers::SetPlayerTeam(RTSPlayers::FirstAIPlayer, RTSPlayers::FirstAIPlayer);
	}
	LastAttack = Now;
	int32 First = 0;
	int32 Second = 0;
	int32 Vehicles = 0;
	int32 Soldiers = 0;
	for (const auto& Unit : *Plan.Units)
	{
		const auto* const Squad = Cast<ASquadController>(Unit.Actor.Get());
		Soldiers += Squad ? Squad->GetSquadUnitsCount() : 0;
		Vehicles += Unit.bIsVehicle && Unit.Actor.IsValid() ? 1 : 0;
		if (Order(Unit, *Plan.Units))
		{
			++(Unit.bIsFar ? Second : First);
		}
	}
	UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE FIGHT_ORDER stamp=%.4f first=%d second=%d vehicles=%d soldiers=%d hostile=%d"),
		RenderStamp(), First, Second, Vehicles, Soldiers, FRTSPlayers::AreHostile(RTSPlayers::HumanPlayer, RTSPlayers::FirstAIPlayer) ? 1 : 0);
}

void FRTSNetSmokeFight::Tick(UWorld& World, const bool bHost, const double Now)
{
	using namespace RTSNetFightPrivate;
	auto* const Channel = RTSNetSmoke::FindSquadDriveChannel(World, bHost);
	if (not Channel || (not bHost && not FRTSNetRole::GetIsConnectedClient(&World)))
	{
		return;
	}
	if (Run.World.Get() != &World)
	{
		Run = FRun();
		RTSNetFightPose::Reset();
		Run.World = &World;
		if (not bHost)
		{
			RegisterCounter(&World, TEXT("fire_through"));
		}
	}
	const double Time = bHost ? Channel->GetFrameHostSeconds() : Channel->GetClientUnits().GetRenderHostSeconds();
	RTSNetFightClock::Stamp = Time;
	constexpr double BreakAt = (Away + Return) / 2;
	if (bHost && not Run.bDroveBreak && Time >= BreakAt)
	{
		Run.bDroveBreak = true;
		DriveBreak(World);
	}
	if (not bHost)
	{
		if (Run.PreviousFrame > 0 && Now > Run.PreviousFrame)
		{
			Run.FrameTimes.Add(float((Now - Run.PreviousFrame) * 1000.));
		}
		Run.PreviousFrame = Now;
		Camera(World, Time, Time);
	}
	if (Time > 0 && Time - Run.Last >= SampleInterval)
	{
		Totals(World, *Channel, Time);
		Run.Last = Time;
	}
	SampleFight(World, *Channel, Time);
}
#endif

void ARTSNetStateChannel::ClientFightPoseCheck_Implementation(const uint64 SoldierKey, const uint32 DueMs,
	const uint8 SampleId)
{
#if RTS_WITH_MAP_TESTS
	if (FRTSNetSmokeFight::Enabled() && RTSNetFightPrivate::Run.World.Get() == GetWorld())
	{
		RTSNetFightPrivate::Run.FollowUps.Add(RTSNetFightPrivate::FFollowUp{SoldierKey, DueMs, SampleId});
	}
#endif
}
