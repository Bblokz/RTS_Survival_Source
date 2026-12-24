// Copyright (C) Bas Blokzijl - All rights reserved.

#include "../CrashSuite.h"

#if RTS_WITH_CRASH_SUITE

#include "Engine/World.h"
#include "TimerManager.h"
#include "RTS_Survival/Game/Net/Events/RTSNetClientDeaths.h"
#include "RTS_Survival/Game/Net/Events/RTSNetClientEvents.h"
#include "RTS_Survival/Game/Net/Events/RTSNetEventSender.h"
#include "RTS_Survival/Game/Net/Events/RTSNetStateSender.h"
#include "RTS_Survival/Game/Net/Orders/RTSOrderExecutor.h"
#include "RTS_Survival/Game/Net/Players/RTSOwnerWire.h"
#include "RTS_Survival/Game/Net/Resume/RTSResumeWire.h"
#include "RTS_Survival/Game/Net/State/RTSNetAckWindow.h"
#include "RTS_Survival/Game/Net/State/RTSNetMoveBatch.h"
#include "RTS_Survival/Game/Net/Vision/RTSVisionWire.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"

namespace RTSCrashSuite::Coop::Net
{
	constexpr int32 HostSeat = 1;
	constexpr int32 EnemySeat = 2;
	constexpr float PumpSeconds = 0.05f;
	constexpr float EngageSeconds = 3.f;
	constexpr float AfterDeathSeconds = 2.f;
	constexpr float FightDistance = 1800.f;
	constexpr float UnitSpacing = 600.f;
	constexpr int32 MaxBatchesPerKind = 32;
	constexpr uint32 FirstAddress = 2;
	constexpr double MillisecondsPerSecond = 1000.0;
	// Late enough for the inbox's rate quota to be full.
	constexpr double InboxSeconds = 100.0;
	const TCHAR* const TankClass = TEXT(
		"/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Rus_Medium/T34/Rus_Vehicle_T3476.Rus_Vehicle_T3476_C");
	const TCHAR* const SquadClass = TEXT("/Game/RTS_Survival/Blueprints/Squads/Rus/Rus_Squad_Mosin.Rus_Squad_Mosin_C");
	const TCHAR* const PlayerTankClass = TEXT(
		"/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Medium/PanzerIV/Ger_Vehicle_PanzerIV_G.Ger_Vehicle_PanzerIV_G_C");

	struct FSourceUnit
	{
		FRTSNetAddress Address;
		TWeakObjectPtr<AActor> Actor;
		bool bSquadPass = false;
	};

	/** Host sender and guest event queue of one connection, fed by real units; shared with the pump timer. */
	struct FFeed
	{
		FRTSNetStateSender Sender;
		FRTSNetClientEvents Guest;
		TArray<FSourceUnit> Sources;
		TArray<TWeakObjectPtr<AActor>> PlayerUnits;
		TArray<TWeakObjectPtr<ASquadController>> Squads;
		TArray<uint8> LastPayload;
		FTimerHandle PumpTimer;
		uint16 Batch = 0;
		uint32 NextSquadId = FRTSNetSquadSlotId::FirstSquadId;
		uint32 NextAddress = FirstAddress;
		int32 Sent = 0;
		int32 Refused = 0;
		int32 Played = 0;
		bool bGuestWaits = false;
		bool bStop = false;

		AActor* Find(const FRTSNetAddress Address) const
		{
			for (const FSourceUnit& Source : Sources)
			{
				if (Source.Address.Key() == Address.Key() && Source.Actor.IsValid())
				{
					return Source.Actor.Get();
				}
			}
			return nullptr;
		}

		TArray<AActor*> GetPlayerUnits() const
		{
			TArray<AActor*> Alive;
			for (const TWeakObjectPtr<AActor>& Unit : PlayerUnits)
			{
				if (Unit.IsValid())
				{
					Alive.Add(Unit.Get());
				}
			}
			return Alive;
		}

		// Tanks, squad controllers and soldiers the host reads from.
		TArray<AActor*> GetSources() const
		{
			TArray<AActor*> Alive;
			for (const FSourceUnit& Source : Sources)
			{
				if (Source.Actor.IsValid())
				{
					Alive.Add(Source.Actor.Get());
				}
			}
			return Alive;
		}

		TArray<AActor*> GetSoldiers() const
		{
			TArray<AActor*> Alive = GetSources();
			Alive.RemoveAll([](const AActor* Actor) { return not Actor->IsA<ASquadUnit>(); });
			return Alive;
		}
	};

	void Deliver(UWorld& World, FFeed& Feed, const TArray<uint8>& Payload, const double RenderSeconds)
	{
		FRTSNetBatchHeader Header;
		const uint8* EntryBytes = nullptr;
		int32 NumEntryBytes = 0;
		if (not FRTSNetMoveBatchReader::TryRead(Payload.GetData(), Payload.Num(), Header, EntryBytes, NumEntryBytes))
		{
			++Feed.Refused;
			return;
		}
		const auto Resolve = [&Feed](const FRTSNetEvent& Event)
		{
			FRTSNetEventTarget Target;
			Target.Actor = Feed.Find(Event.Address);
			Target.bGone = Target.Actor == nullptr;
			Target.bWait = Feed.bGuestWaits && not Target.bGone;
			return Target;
		};
		const auto Play = [&Feed](const FRTSNetEvent&, AActor* Actor, float, bool)
		{
			Feed.Played += IsValid(Actor) ? 1 : 0;
		};
		const FRTSNetEventPlayout Playout{RenderSeconds, Resolve, Play, &World, nullptr};
		const TConstArrayView<uint8> Entries(EntryBytes, NumEntryBytes);
		if (Feed.Guest.Receive(Header, Entries, Playout, 0) != ERTSNetEventRead::Ok)
		{
			++Feed.Refused;
		}
		Feed.Guest.Draw(Playout);
	}

	void SendKind(UWorld& World, FFeed& Feed, const ERTSNetBatchEntryKind Kind, const uint32 Stamp)
	{
		FRTSNetMoveBatchWriter Writer;
		FRTSNetEventStats Stats;
		for (int32 Count = 0; Count < MaxBatchesPerKind && Feed.Sender.HasDue(Kind); ++Count)
		{
			Writer.Begin(0, Stamp, ++Feed.Batch, Kind);
			if (FRTSNetEventWire::HasGeneration(Kind))
			{
				(void)Writer.TryAppendRosterGeneration(0);
			}
			if (not Feed.Sender.Stage(Kind, Writer))
			{
				return;
			}
			Feed.Sender.Commit(Feed.Batch, Stats);
			Feed.LastPayload = Writer.GetPayload();
			++Feed.Sent;
			Deliver(World, Feed, Feed.LastPayload, Stamp / MillisecondsPerSecond);
			// Every second batch is lost, so its rows are staged again after their sources may have died.
			if (Feed.Batch % 2 == 0)
			{
				Feed.Sender.ReleaseBatchSlot(Feed.Batch);
				continue;
			}
			FRTSNetAckedBatches Acked;
			Acked.BatchNumbers[0] = Feed.Batch;
			Acked.Num = 1;
			Feed.Sender.NoteBatchesAcked(Acked);
		}
	}

	void Pump(UWorld& World, FFeed& Feed)
	{
		const uint32 Stamp = static_cast<uint32>(World.GetTimeSeconds() * MillisecondsPerSecond);
		Feed.Sender.BeginPoll(Stamp);
		for (const FSourceUnit& Source : Feed.Sources)
		{
			if (Source.Actor.IsValid())
			{
				(void)Feed.Sender.Poll(*Source.Actor, Source.Address, Source.bSquadPass);
			}
		}
		Feed.Sender.EndPoll();
		FRTSNetEventFrame Frame;
		Frame.StampMs = Stamp;
		Feed.Sender.Prepare(Frame);
		SendKind(World, Feed, ERTSNetBatchEntryKind::SoldierState, Stamp);
		SendKind(World, Feed, ERTSNetBatchEntryKind::MountAim, Stamp);
		SendKind(World, Feed, ERTSNetBatchEntryKind::Look, Stamp);
	}

	void StartPump(UWorld& World, const TSharedRef<FFeed>& Feed)
	{
		const TWeakObjectPtr<UWorld> WeakWorld(&World);
		World.GetTimerManager().SetTimer(Feed->PumpTimer, FTimerDelegate::CreateLambda([WeakWorld, Feed]()
		{
			if (not WeakWorld.IsValid())
			{
				return;
			}
			if (Feed->bStop || Feed->GetSources().IsEmpty())
			{
				WeakWorld->GetTimerManager().ClearTimer(Feed->PumpTimer);
				return;
			}
			Pump(*WeakWorld, *Feed);
		}), PumpSeconds, true);
	}

	void AddSource(FFeed& Feed, AActor* Actor, const bool bSquadPass)
	{
		if (IsValid(Actor))
		{
			Feed.Sources.Add(FSourceUnit{FRTSNetAddress{Feed.NextAddress++, ERTSNetAddressKind::Pawn}, Actor, bSquadPass});
		}
	}

	void AddSoldiers(FFeed& Feed, ASquadController& Squad)
	{
		const uint32 SquadId = Feed.NextSquadId++;
		uint8 Slot = 0;
		for (ASquadUnit* Soldier : Squad.GetSquadUnitsChecked())
		{
			if (not IsValid(Soldier) || Slot >= FRTSNetSquadSlotId::MaxSlots)
			{
				continue;
			}
			const uint64 Id = FRTSNetSquadSlotId{SquadId, Slot++}.ToUnitId().Value;
			Feed.Sources.Add(FSourceUnit{FRTSNetAddress{Id, ERTSNetAddressKind::Soldier}, Soldier, false});
		}
	}

	// Enemy tanks and squads that shoot at player tanks, so turrets and soldiers hold targets.
	void SpawnFight(FScenario& Scenario, FFeed& Feed)
	{
		for (int32 Index = 0; Index < 2; ++Index)
		{
			const float Side = Index * UnitSpacing;
			AActor* Tank = Scenario.SpawnUnit(TankClass, EnemySeat, Scenario.GetGround(FVector(0.f, Side, 0.f)));
			AddSource(Feed, Tank, false);
			ASquadController* Squad = Scenario.SpawnUnitAs<ASquadController>(
				SquadClass, EnemySeat, Scenario.GetGround(FVector(-UnitSpacing, Side, 0.f)));
			if (IsValid(Squad))
			{
				AddSource(Feed, Squad, true);
				Feed.Squads.Add(Squad);
			}
			Feed.PlayerUnits.Add(Scenario.SpawnUnit(PlayerTankClass, HostSeat,
			                                        Scenario.GetGround(FVector(FightDistance, Side, 0.f))));
		}
	}

	void QueueFight(FScenario& Scenario, const TSharedRef<FFeed>& Feed)
	{
		Scenario.Do(TEXT("spawn_fight"), [&Scenario, Feed]() { SpawnFight(Scenario, Feed.Get()); })
		        .Wait(1.f)
		        .Do(TEXT("start_feed"), [&Scenario, Feed]()
		        {
			        for (const TWeakObjectPtr<ASquadController>& Squad : Feed->Squads)
			        {
				        if (Squad.IsValid())
				        {
					        AddSoldiers(Feed.Get(), *Squad);
				        }
			        }
			        StartPump(Scenario.GetWorld(), Feed);
		        })
		        .Wait(EngageSeconds)
		        .Do(TEXT("feed_runs"), [&Scenario, Feed]()
		        {
			        (void)Scenario.Check(Feed->Sent > 0, TEXT("host_sends_state"));
			        (void)Scenario.Check(Feed->Refused == 0, TEXT("guest_reads_host_batches"));
		        });
	}

	void EndFeed(FScenario& Scenario, FFeed& Feed)
	{
		(void)Scenario.Check(Feed.Refused == 0, TEXT("guest_reads_batches_after_death"));
		Feed.bStop = true;
		Scenario.GetWorld().GetTimerManager().ClearTimer(Feed.PumpTimer);
	}

	/** Targets, shooters and soldiers die while the host samples them for a guest; then an address is reused. */
	RTS_CRASH_SCENARIO(FCoopNetStateSourcesDie, "Coop.Net.State.SourcesDie", EGroup::Coop,
	                   TEXT("targets"), TEXT("sources"), TEXT("soldiers"))
	{
		const TSharedRef<FFeed> Feed = MakeShared<FFeed>();
		QueueFight(Scenario, Feed);
		Scenario.KillPoint(TEXT("targets"), [Feed]() { return Feed->GetPlayerUnits(); })
		        .KillPoint(TEXT("sources"), [Feed]() { return Feed->GetSources(); })
		        .KillPoint(TEXT("soldiers"), [Feed]() { return Feed->GetSoldiers(); })
		        .Wait(AfterDeathSeconds)
		        .Do(TEXT("reuse_addresses"), [&Scenario, Feed]()
		        {
			        AActor* Replacement = Scenario.SpawnUnit(TankClass, EnemySeat,
			                                                 Scenario.GetGround(FVector(0.f, -UnitSpacing, 0.f)));
			        if (not IsValid(Replacement) || Feed->Sources.IsEmpty())
			        {
				        return;
			        }
			        Feed->Sources[0].Actor = Replacement;
			        Feed->Sources[0].bSquadPass = false;
			        Feed->Sender.MarkChanged(Feed->Sources[0].Address, true);
			        Feed->Sender.MarkAllDirty();
		        })
		        .Wait(1.f)
		        .Do(TEXT("forget_and_restart"), [Feed]()
		        {
			        if (not Feed->Sources.IsEmpty())
			        {
				        Feed->Sender.Forget(Feed->Sources.Last().Address);
			        }
		        })
		        .Wait(0.5f)
		        .Do(TEXT("restart"), [Feed]() { Feed->Sender.Restart(); })
		        .Wait(0.5f)
		        .Do(TEXT("end_feed"), [&Scenario, Feed]() { EndFeed(Scenario, Feed.Get()); });
	}

	/** The guest holds events for units it cannot show yet; those units die before the events are played. */
	RTS_CRASH_SCENARIO(FCoopNetEventsHeld, "Coop.Net.Events.HeldUnitsDie", EGroup::Coop, TEXT("held"))
	{
		const TSharedRef<FFeed> Feed = MakeShared<FFeed>();
		QueueFight(Scenario, Feed);
		Scenario.Do(TEXT("guest_waits"), [Feed]()
		        {
			        Feed->bGuestWaits = true;
			        Feed->Sender.MarkAllDirty();
		        })
		        .Wait(0.5f)
		        .KillPoint(TEXT("held"), [Feed]() { return Feed->GetSources(); })
		        .Do(TEXT("guest_ready"), [Feed]() { Feed->bGuestWaits = false; })
		        .Wait(AfterDeathSeconds)
		        .Do(TEXT("reset_guest"), [&Scenario, Feed]()
		        {
			        const auto Resolve = [Feed](const FRTSNetEvent& Event)
			        {
				        FRTSNetEventTarget Target;
				        Target.Actor = Feed->Find(Event.Address);
				        Target.bGone = Target.Actor == nullptr;
				        return Target;
			        };
			        const auto Play = [](const FRTSNetEvent&, AActor*, float, bool)
			        {
			        };
			        const double Now = Scenario.GetWorld().GetTimeSeconds();
			        Feed->Guest.Reset(FRTSNetEventPlayout{Now, Resolve, Play, &Scenario.GetWorld(), nullptr});
		        })
		        .Do(TEXT("end_feed"), [&Scenario, Feed]() { EndFeed(Scenario, Feed.Get()); });
	}

	// Damaged and cut copies of a real host batch, read by a fresh guest.
	int32 FeedDamagedBatches(UWorld& World, FFeed& Feed, const TArray<uint8>& Payload)
	{
		int32 TruncatedAccepted = 0;
		for (int32 Length = 0; Length < Payload.Num(); ++Length)
		{
			const TArray<uint8> Short(Payload.GetData(), Length);
			const int32 RefusedBefore = Feed.Refused;
			Feed.Guest = FRTSNetClientEvents();
			Deliver(World, Feed, Short, World.GetTimeSeconds());
			TruncatedAccepted += Feed.Refused == RefusedBefore ? 1 : 0;
		}
		constexpr uint8 Damage[] = {0x00, 0x01, 0x7F, 0x80, 0xFF};
		for (int32 Position = 0; Position < Payload.Num(); ++Position)
		{
			for (const uint8 Value : Damage)
			{
				TArray<uint8> Broken = Payload;
				Broken[Position] = Value;
				Feed.Guest = FRTSNetClientEvents();
				Deliver(World, Feed, Broken, World.GetTimeSeconds());
			}
		}
		return TruncatedAccepted;
	}

	/** A real state batch is truncated and corrupted after its sources died; the guest must refuse or ignore it. */
	RTS_CRASH_SCENARIO(FCoopNetDamagedBatches, "Coop.Net.Events.DamagedBatches", EGroup::Coop, TEXT("sent"))
	{
		const TSharedRef<FFeed> Feed = MakeShared<FFeed>();
		QueueFight(Scenario, Feed);
		Scenario.Do(TEXT("stop_pump"), [&Scenario, Feed]() { EndFeed(Scenario, Feed.Get()); })
		        .KillPoint(TEXT("sent"), [Feed]() { return Feed->GetSources(); })
		        .Do(TEXT("damaged_batches"), [&Scenario, Feed]()
		        {
			        const TArray<uint8> Payload = Feed->LastPayload;
			        if (not Scenario.Check(not Payload.IsEmpty(), TEXT("has_a_batch")))
			        {
				        return;
			        }
			        const int32 Accepted = FeedDamagedBatches(Scenario.GetWorld(), Feed.Get(), Payload);
			        (void)Scenario.Check(Accepted == 0, TEXT("truncated_batches_refused"));
		        });
	}

	// ---- The guest's ledger of deaths.

	struct FLedgerState
	{
		FRTSNetDeathLedger Ledger;
		TArray<TWeakObjectPtr<AActor>> Bodies;
		TArray<FRTSNetAddress> Addresses;
		TWeakObjectPtr<AActor> Wreck;

		TArray<AActor*> GetBodies() const
		{
			TArray<AActor*> Alive;
			for (const TWeakObjectPtr<AActor>& Body : Bodies)
			{
				if (Body.IsValid())
				{
					Alive.Add(Body.Get());
				}
			}
			return Alive;
		}
	};

	void FillLedger(FScenario& Scenario, FLedgerState& State)
	{
		for (int32 Index = 0; Index < 4; ++Index)
		{
			AActor* Body = Scenario.SpawnUnit(TankClass, EnemySeat,
			                                  Scenario.GetGround(FVector(0.f, Index * UnitSpacing, 0.f)));
			if (not IsValid(Body))
			{
				continue;
			}
			const FRTSNetAddress Address{FirstAddress + Index, ERTSNetAddressKind::Pawn};
			State.Bodies.Add(Body);
			State.Addresses.Add(Address);
			State.Ledger.Expect(Address.Key());
			(void)Scenario.Check(State.Ledger.Retain(*Body, Address, 0, 0), TEXT("ledger_retains"));
			// Half of them are already playing their death.
			if (Index % 2 == 0)
			{
				State.Ledger.Begin(*Body, Address);
			}
		}
		AActor* Wreck = Scenario.GetWorld().SpawnActor<AActor>();
		Scenario.Track(Wreck);
		State.Wreck = Wreck;
		if (IsValid(Wreck) && not State.Addresses.IsEmpty())
		{
			FRTSNetDressingBlock Block;
			Block.Source = State.Addresses.Last();
			State.Ledger.ShowOrHold(*Wreck, Block);
		}
	}

	void PlayLedger(FScenario& Scenario, FLedgerState& State)
	{
		for (int32 Index = 0; Index < State.Addresses.Num(); ++Index)
		{
			const FRTSNetAddress Address = State.Addresses[Index];
			FRTSNetEvent Death;
			Death.Type = ERTSNetEventType::Death;
			Death.Address = Address;
			AActor* Found = State.Ledger.FindDeathBody(Death);
			(void)Scenario.Check(Found == nullptr || IsValid(Found), TEXT("death_body_alive_or_none"));
			AActor* Body = State.Bodies[Index].Get();
			if (IsValid(Body))
			{
				(void)State.Ledger.IsSoldierDeathBody(*Body);
				FRTSNetDeathLedger::Hide(*Body);
			}
		}
		(void)State.Ledger.Waiting();
		for (int32 Index = 0; Index < State.Addresses.Num(); ++Index)
		{
			State.Ledger.ReleasePawn(State.Addresses[Index].Key(), State.Bodies[Index].Get());
			State.Ledger.Complete(State.Addresses[Index]);
		}
		(void)State.Ledger.Waiting();
	}

	void FeedDamagedWreck(FScenario& Scenario, const FRTSNetAddress Source)
	{
		FRTSNetDressingBlock Block;
		Block.Source = Source;
		TArray<uint8> Extra;
		(void)Scenario.Check(FRTSNetWreckWire::Pack(Block, Extra), TEXT("wreck_packs"));
		for (int32 Length = 0; Length <= Extra.Num(); ++Length)
		{
			FRTSNetDressingBlock Out;
			(void)FRTSNetWreckWire::Read(TConstArrayView<uint8>(Extra.GetData(), Length), Out);
		}
		for (int32 Position = 0; Position < Extra.Num(); ++Position)
		{
			for (int32 Value = 0; Value <= MAX_uint8; ++Value)
			{
				TArray<uint8> Broken = Extra;
				Broken[Position] = static_cast<uint8>(Value);
				FRTSNetDressingBlock Out;
				(void)FRTSNetWreckWire::Read(Broken, Out);
			}
		}
	}

	/** Units and then a hidden wreck copy die while the death ledger still holds them. */
	RTS_CRASH_SCENARIO(FCoopNetDeathLedger, "Coop.Net.Deaths.BodiesDie", EGroup::Coop, TEXT("retained"), TEXT("hidden"))
	{
		const TSharedRef<FLedgerState> State = MakeShared<FLedgerState>();
		Scenario.Do(TEXT("fill_ledger"), [&Scenario, State]() { FillLedger(Scenario, State.Get()); })
		        .Wait(1.f)
		        .KillPoint(TEXT("retained"), [State]() { return State->GetBodies(); })
		        .Do(TEXT("hide_bodies"), [State]()
		        {
			        for (const TWeakObjectPtr<AActor>& Body : State->Bodies)
			        {
				        if (Body.IsValid())
				        {
					        FRTSNetDeathLedger::Hide(*Body);
				        }
			        }
		        })
		        .Wait(0.5f)
		        .KillPoint(TEXT("hidden"), [State]() { return State->GetBodies(); })
		        .Wait(0.5f)
		        .Do(TEXT("drop_wreck_copy"), [&Scenario, State]()
		        {
			        // The hidden wreck has no health, so it is destroyed here instead of being a kill-point victim.
			        if (Scenario.GetHasKilled())
			        {
				        Scenario.Kill(State->Wreck.Get(), EDeath::Destroy);
				        Scenario.CollectGarbageNow();
			        }
		        })
		        .Do(TEXT("play_ledger"), [&Scenario, State]()
		        {
			        PlayLedger(Scenario, State.Get());
			        if (not State->Addresses.IsEmpty())
			        {
				        FeedDamagedWreck(Scenario, State->Addresses[0]);
			        }
		        });
	}

	// ---- Guest orders that name units which die before the host runs them.

	struct FOrderState
	{
		FRTSOrderResolver Resolver;
		FRTSOrderInbox Inbox;
		TArray<TWeakObjectPtr<AActor>> Units;
		TWeakObjectPtr<AActor> Target;
		TArray<FRTSOrderAddress> Keys;
		FRTSOrderAddress TargetKey;

		TArray<AActor*> GetUnits() const
		{
			TArray<AActor*> Alive;
			for (const TWeakObjectPtr<AActor>& Unit : Units)
			{
				if (Unit.IsValid())
				{
					Alive.Add(Unit.Get());
				}
			}
			return Alive;
		}

		TArray<AActor*> GetTarget() const
		{
			TArray<AActor*> Alive;
			if (Target.IsValid())
			{
				Alive.Add(Target.Get());
			}
			return Alive;
		}
	};

	FRTSOrderAddress PublishUnit(FScenario& Scenario, FOrderState& State, AActor* Unit, const uint32 Id)
	{
		const FRTSNetAddress Address{Id, ERTSNetAddressKind::Pawn};
		FRTSStartWire Layout;
		if (not Scenario.Check(IsValid(Unit) && State.Resolver.Publish(Unit, Address, Layout), TEXT("unit_published")))
		{
			return FRTSOrderAddress();
		}
		return State.Resolver.Bindings.FindChecked(Address.Key()).Key;
	}

	void SpawnOrderUnits(FScenario& Scenario, FOrderState& State)
	{
		const TCHAR* const Classes[] = {TankClass, SquadClass, TankClass};
		uint32 Id = FirstAddress;
		for (const TCHAR* ClassPath : Classes)
		{
			AActor* Unit = Scenario.SpawnUnit(ClassPath, EnemySeat,
			                                  Scenario.GetGround(FVector(0.f, (Id - FirstAddress) * UnitSpacing, 0.f)));
			State.Units.Add(Unit);
			State.Keys.Add(PublishUnit(Scenario, State, Unit, Id++));
		}
		AActor* Target = Scenario.SpawnUnit(PlayerTankClass, HostSeat,
		                                    Scenario.GetGround(FVector(FightDistance, 0.f, 0.f)));
		State.Target = Target;
		State.TargetKey = PublishUnit(Scenario, State, Target, Id);
	}

	// Sends an attack order for the published units; it waits in the inbox until the host drains it.
	void SendAttackOrder(FScenario& Scenario, FOrderState& State)
	{
		FRTSOrderIntent Order;
		Order.Type = ERTSPlayerCommandType::UnitOrder;
		Order.Kind = ERTSUnitOrderKind::AttackActor;
		Order.Sources = State.Keys;
		Order.Target = State.TargetKey;
		TArray<uint8> Bytes;
		if (not Scenario.Check(FRTSOrderCodec::Encode(Order, Bytes), TEXT("order_encodes")))
		{
			return;
		}
		for (const FRTSStartWire& Part : FRTSOrderCodec::Parts(1, Bytes))
		{
			FRTSOrderReceipt Answer;
			(void)Scenario.Check(State.Inbox.Receive(Part, InboxSeconds, Answer), TEXT("order_admitted"));
		}
		for (int32 Length = 0; Length < Bytes.Num(); ++Length)
		{
			FRTSOrderIntent Out;
			const TArray<uint8> Short(Bytes.GetData(), Length);
			(void)Scenario.Check(not FRTSOrderCodec::Decode(Short, Out), TEXT("truncated_order_refused"));
		}
		constexpr uint8 Damage[] = {0x00, 0x01, 0x7F, 0x80, 0xFF};
		for (int32 Position = 0; Position < Bytes.Num(); ++Position)
		{
			for (const uint8 Value : Damage)
			{
				TArray<uint8> Broken = Bytes;
				Broken[Position] = Value;
				FRTSOrderIntent Out;
				(void)FRTSOrderCodec::Decode(Broken, Out);
				for (const FRTSStartWire& Part : FRTSOrderCodec::Parts(1, Broken))
				{
					FRTSStartWire Cut = Part;
					Cut.Data.SetNum(FMath::Min(Position, Cut.Data.Num()));
					FRTSOrderInbox Fresh;
					FRTSOrderReceipt Answer;
					(void)Fresh.Receive(Part, InboxSeconds, Answer);
					(void)Fresh.Receive(Cut, InboxSeconds, Answer);
				}
			}
		}
	}

	// The unit half of FRTSOrderExecutor::Execute; the rest of it needs a registered two-player match.
	void RunQueuedOrder(FScenario& Scenario, FOrderState& State, FRTSOrderWork& Work)
	{
		FRTSOrderExecutor Executor{
			Scenario.GetWorld(), State.Resolver, Work.Intent, static_cast<uint8>(EnemySeat),
			static_cast<uint8>(EnemySeat), FRTSPlayerCommand()
		};
		AActor* Target = State.Resolver.Resolve(Work.Intent.Target);
		for (const FRTSOrderAddress& Key : Work.Intent.Sources)
		{
			AActor* Unit = State.Resolver.Resolve(Key);
			(void)Scenario.Check(Unit == nullptr || IsValid(Unit), TEXT("source_alive_or_none"));
			const ECommandQueueError Error = Executor.Preflight(Unit);
			if (Error != ECommandQueueError::NoError)
			{
				continue;
			}
			(void)FRTSOrderExecutor::ValidTarget(*Unit, Target, Work.Intent.Kind, EnemySeat);
		}
		for (const TWeakObjectPtr<AActor>& Unit : State.Units)
		{
			FQueueCommand Queued;
			Queued.OrderSeat = static_cast<uint8>(EnemySeat);
			Queued.OrderViewer = static_cast<uint8>(EnemySeat);
			Queued.OrderKind = static_cast<uint8>(ERTSUnitOrderKind::AttackActor);
			Queued.TargetActor = State.Target;
			(void)FRTSOrderExecutor::StillAllowed(Unit.Get(), Queued);
		}
	}

	void DrainAndRepublish(FScenario& Scenario, FOrderState& State)
	{
		int32 Dispatched = 0;
		State.Inbox.Drain(
			[&Scenario, &State](FRTSOrderWork& Work) { RunQueuedOrder(Scenario, State, Work); },
			[&Dispatched](const FRTSOrderReceipt&) { ++Dispatched; });
		(void)Scenario.Check(Dispatched == 1, TEXT("queued_order_runs"));
		AActor* Replacement = Scenario.SpawnUnit(TankClass, EnemySeat,
		                                         Scenario.GetGround(FVector(-UnitSpacing, 0.f, 0.f)));
		if (not IsValid(Replacement) || State.Units[0].IsValid())
		{
			return;
		}
		// The dead unit's address goes to a new unit: the old key must not reach it.
		(void)PublishUnit(Scenario, State, Replacement, FirstAddress);
		(void)Scenario.Check(State.Resolver.Resolve(State.Keys[0]) == nullptr, TEXT("old_key_refused"));
	}

	/** An attack order waits in the host's inbox while its units or its target die. */
	RTS_CRASH_SCENARIO(FCoopNetOrderDead, "Coop.Net.Orders.UnitsDieBeforeDispatch", EGroup::Coop,
	                   TEXT("units"), TEXT("target"))
	{
		const TSharedRef<FOrderState> State = MakeShared<FOrderState>();
		Scenario.Do(TEXT("spawn_and_publish"), [&Scenario, State]() { SpawnOrderUnits(Scenario, State.Get()); })
		        .Wait(1.f)
		        .Do(TEXT("send_order"), [&Scenario, State]() { SendAttackOrder(Scenario, State.Get()); })
		        .KillPoint(TEXT("units"), [State]() { return State->GetUnits(); })
		        .KillPoint(TEXT("target"), [State]() { return State->GetTarget(); })
		        .Do(TEXT("drain"), [&Scenario, State]() { DrainAndRepublish(Scenario, State.Get()); })
		        .Wait(1.f);
	}

	// ---- Decoders of the other guest channels.

	// Calls the reader on every truncation and every value of every single byte.
	void DamageEveryByte(const TArray<uint8>& Bytes, TFunctionRef<void(FRTSStartWire&)> Read)
	{
		for (int32 Length = 0; Length < Bytes.Num(); ++Length)
		{
			FRTSStartWire Wire;
			Wire.Data = TArray<uint8>(Bytes.GetData(), Length);
			Read(Wire);
		}
		for (int32 Position = 0; Position < Bytes.Num(); ++Position)
		{
			for (int32 Value = 0; Value <= MAX_uint8; ++Value)
			{
				FRTSStartWire Wire;
				Wire.Data = Bytes;
				Wire.Data[Position] = static_cast<uint8>(Value);
				Read(Wire);
			}
		}
	}

	void DamageWires(FScenario& Scenario, const uint64 DeadAddress)
	{
		FOwnerNotice Notice;
		Notice.Address = DeadAddress;
		FOwnerPacket Packet = Notice.Encode();
		DamageEveryByte(Packet.Body.Data, [](FRTSStartWire& Wire)
		{
			FOwnerNotice Out;
			(void)Out.Decode(Wire);
		});

		FRTSVisionRow Row;
		Row.Key.Address = DeadAddress;
		Row.Key.Incarnation = 1;
		Row.Revision = 1;
		Row.Effective = 1;
		Row.Owner = RTSVision::Guest;
		Row.Radius = 1000;
		Row.bEnabled = true;
		FRTSStartWire VisionWire;
		Row.Write(VisionWire, false);
		FRTSVisionStream Stream;
		DamageEveryByte(VisionWire.Data, [&Stream](FRTSStartWire& Wire)
		{
			FRTSVisionRow Out;
			if (FRTSVisionRow::Read(Wire, false, Out))
			{
				(void)Stream.Apply(Out, 1);
				Stream.Advance(2);
			}
		});
		Stream.Forget(Row.Key);
		Stream.Advance(3);

		FRTSSnapshotManifest Manifest;
		Manifest.Id = 1;
		FRTSStartWire ManifestWire = Manifest.Encode();
		DamageEveryByte(ManifestWire.Data, [](FRTSStartWire& Wire)
		{
			FRTSSnapshotManifest Out;
			(void)Out.Decode(Wire);
		});

		FRTSOrderReceipt Receipt;
		Receipt.Id = 1;
		Receipt.Accepted = 1;
		FRTSStartWire ReceiptWire;
		Receipt.Write(ReceiptWire);
		DamageEveryByte(ReceiptWire.Data, [](FRTSStartWire& Wire)
		{
			FRTSOrderReceipt Out;
			(void)Out.Read(Wire);
		});
		(void)Scenario.Check(not ReceiptWire.Data.IsEmpty(), TEXT("wires_written"));
	}

	/** Owner notices, vision rows, snapshot manifests and receipts, cut and corrupted after a unit died. */
	RTS_CRASH_SCENARIO(FCoopNetDamagedWires, "Coop.Net.Wires.Damaged", EGroup::Coop, TEXT("encoded"))
	{
		const TSharedRef<TWeakObjectPtr<AActor>> Unit = MakeShared<TWeakObjectPtr<AActor>>();
		Scenario.Do(TEXT("spawn_unit"), [&Scenario, Unit]()
		        {
			        *Unit = Scenario.SpawnUnit(TankClass, EnemySeat, Scenario.GetGround(FVector::ZeroVector));
		        })
		        .Wait(0.5f)
		        .KillPoint(TEXT("encoded"), [Unit]()
		        {
			        TArray<AActor*> Alive;
			        if (Unit->IsValid())
			        {
				        Alive.Add(Unit->Get());
			        }
			        return Alive;
		        })
		        .Do(TEXT("damage_wires"), [&Scenario]() { DamageWires(Scenario, FirstAddress); });
	}
}

#endif // RTS_WITH_CRASH_SUITE
