// Copyright (C) Bas Blokzijl - All rights reserved.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
#include "Misc/AutomationTest.h"
#include "Engine/World.h"
#include "IpNetDriver.h"
#include "Components/SceneComponent.h"
#include "RTS_Survival/Game/Net/State/RTSNetStateChannel.h"
#include "RTS_Survival/Game/Net/Events/RTSNetClientDeaths.h"
#include "RTS_Survival/Game/Net/Events/RTSNetEventWire.h"
#include "RTS_Survival/Game/Net/Seeding/RTSSeededMapRoll.h"
#include "RTS_Survival/MasterObjects/HealthBase/HPActorObjectsMaster.h"
#include "RTS_Survival/Units/Aircraft/VTOLDropship/VTOLDropshipAircraft.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetBurstBudgetTest, "RTS.Net.Events.BurstBudget",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetBurstBudgetTest::RunTest(const FString&)
{
	FRTSNetBurstCopyBudget Budget;
	Budget.Observe(200, 197);
	TestFalse(TEXT("below entry threshold"), Budget.CanCopy(1., 0));
	Budget.Observe(200, 196);
	TestTrue(TEXT("enter at two percent"), Budget.CanCopy(1., 0));
	TestFalse(TEXT("assured waiting"), Budget.CanCopy(1., 1));
	Budget.Observe(200, 197);
	TestTrue(TEXT("hysteresis"), Budget.CanCopy(1., 0));
	TestTrue(TEXT("full allowance"), Budget.Reserve(1.95, Budget.BytesPerSecond));
	TestFalse(TEXT("no boundary burst"), Budget.Reserve(2.01, 1));
	TestTrue(TEXT("rolling window drains"), Budget.Reserve(3.1, 1));
	Budget.Refused(3.1);
	TestFalse(TEXT("back off on congestion"), Budget.CanCopy(3.5, 0));
	TestTrue(TEXT("retry after cooldown"), Budget.CanCopy(4.2, 0));
	Budget.Observe(200, 198);
	TestFalse(TEXT("leave at one percent"), Budget.CanCopy(4.2, 0));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetDropshipStageTest, "RTS.Net.Events.DropshipStage",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetDropshipStageTest::RunTest(const FString&)
{
	constexpr int32 StageBytes = 2;
	constexpr float Seconds = 8.f;
	for (const auto Stage : {EVTOLDropshipAircraftState::Descending, EVTOLDropshipAircraftState::Landed,
		EVTOLDropshipAircraftState::PreparingVto, EVTOLDropshipAircraftState::Ascending})
	{
		FRTSNetEvent Event;
		Event.Type = ERTSNetEventType::Look;
		Event.Address = {42, ERTSNetAddressKind::Pawn};
		Event.Body[0] = uint8(1 << int32(ERTSNetLookField::Mode));
		AVTOLDropshipAircraft::NetCopy_PackStage(Stage, Seconds, MakeArrayView(Event.Body + 1, StageBytes));
		Event.Size = 1 + StageBytes;
		// The host silently keeps back what the format cannot read, so the guest would never hear of a landing.
		TestTrue(TEXT("stage can be sent"), FRTSNetEventWire::Valid(Event));
		constexpr uint8 HasSecondByte = 0x80;
		Event.Body[1] &= ~HasSecondByte;
		TestFalse(TEXT("second byte must be announced"), FRTSNetEventWire::Valid(Event));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetReviewWorldTest, "RTS.Net.Events.ReviewWorld",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetReviewWorldTest::RunTest(const FString&)
{
	UWorld* const World = UWorld::CreateWorld(EWorldType::EditorPreview, false);
	if (not TestNotNull(TEXT("preview world"), World))
	{
		return false;
	}
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	auto* const Channel = World->SpawnActor<ARTSNetStateChannel>(Params);
	auto* const Puppet = World->SpawnActor<ASquadUnit>(Params);
	auto* const First = World->SpawnActor<AHPActorObjectsMaster>(Params);
	auto* const Second = World->SpawnActor<AHPActorObjectsMaster>(Params);
	auto* const Third = World->SpawnActor<AHPActorObjectsMaster>(Params);
	if (not Channel || not Puppet || not First || not Second || not Third)
	{
		World->DestroyWorld(false);
		return false;
	}
	FRTSNetMapIds Map;
	for (AActor* const Actor : {First, Second, Third})
	{
		Actor->Tags.AddUnique(FRTSSeededMapRoll::SeededSpawnTag());
	}
	Map.M_ProxyNames.Add(FObjectKey(First), TEXT("equal"));
	Map.M_ProxyNames.Add(FObjectKey(Second), TEXT("equal"));
	if (not Second->GetRootComponent())
	{
		auto* const Root = NewObject<USceneComponent>(Second);
		Second->SetRootComponent(Root);
		Root->RegisterComponent();
	}
	TestTrue(TEXT("child moves before map build"), Second->SetActorLocation(FVector(300., 200., 0.)));
	Map.M_ProxySlots.Add(TEXT("early#0"), 0);
	Map.Build(*World);
	TestTrue(TEXT("unbound child never adds a local key"), Map.Count == 3 && Map.M_Ids.Num() == 2
		&& not Map.M_Ids.Contains(FObjectKey(Third)));
	FRTSNetMapIds Captured;
	Captured.M_ProxyNames = Map.M_ProxyNames;
	Captured.M_ProxyNames.Add(FObjectKey(Third), TEXT("early#0"));
	Captured.M_ProxySlots.Add(TEXT("early#0"), 0);
	Captured.Build(*World);
	TestTrue(TEXT("duplicate, moved and early proxy preserve identical keys"), Captured.Count == Map.Count
		&& Captured.Checksum == Map.Checksum && Captured.M_Ids.Num() == 3);
	FRTSNetMapIds FailedProxy;
	FailedProxy.M_ProxyNames = Captured.M_ProxyNames;
	FailedProxy.M_ProxySlots.Add(TEXT("missing#0"), 0);
	FailedProxy.Build(*World);
	const uint32 Reserved = FailedProxy.M_ProxySlots.FindRef(TEXT("missing#0"));
	TestTrue(TEXT("failed proxy reserves an empty id"), FailedProxy.Count == 4 && Reserved > 0
		&& Reserved <= uint32(FailedProxy.Actors.Num()) && not FailedProxy.Actors[Reserved - 1].IsValid());
	AddExpectedError(TEXT("MAP_IDS_FAILED"), EAutomationExpectedErrorFlags::Contains, 1);
	Channel->HandleStreamVerdict(uint8(ERTSNetWireVerdict::MapIds));
	TestTrue(TEXT("map rejection leaves movement usable"), Channel->bM_MapMismatch && not Channel->GetHasWireMismatch());

	auto& ClientWorld = Channel->M_ClientWorld;
	FRTSNetMapActorKey Missing;
	Missing.ActorName = TEXT("MissingReviewActor");
	Map.bVerified = false;
	Map.SetClientMode(true);
	ClientWorld.M_BeforeMapIds.Add(Missing);
	ClientWorld.M_OwnersBeforeMapIds.Emplace(Missing, uint8(1));
	ClientWorld.FlushMapRecords(*World, &Map);
	TestTrue(TEXT("hold during verification"), ClientWorld.M_BeforeMapIds.Num() == 1
		&& ClientWorld.M_OwnersBeforeMapIds.Num() == 1);
	Map.bRejected = true;
	ClientWorld.FlushMapRecords(*World, &Map);
	TestTrue(TEXT("rejection runs both M1 lookups"), ClientWorld.GetStats().MapActorsNotFound == 1
		&& ClientWorld.GetStats().MapActorOwnersNotFound == 1);
	Map.bRejected = false;
	Map.SetClientMode(false);
	ClientWorld.M_OwnersBeforeMapIds.Emplace(Missing, uint8(2));
	ClientWorld.FlushMapRecords(*World, &Map);
	TestTrue(TEXT("disabled channel never waits for ids"), not Map.bEventsActive && not Map.WaitingForVerification()
		&& ClientWorld.GetStats().MapActorOwnersNotFound == 2);
	FRTSNetEvent Delta;
	Delta.Address = {22, ERTSNetAddressKind::Map};
	Delta.Type = ERTSNetEventType::Break;
	Delta.Body[0] = uint8(ERTSNetFacet::Stage);
	Delta.Body[1] = 2;
	Delta.Size = 4;
	FRTSNetObjectStates Objects;
	FRTSNetObjectStates::FSnapshot Snapshot;
	Snapshot.Actor = First;
	Snapshot.Record.Address = Delta.Address.Key();
	Snapshot.Record.Facet = Delta.Body[0];
	Snapshot.Record.Version = 2;
	Snapshot.Record.Body.Add(1);
	Objects.Offer(*Channel, Snapshot);
	TestEqual(TEXT("failed map rejects baseline"), Channel->GetHostWorldRecords().GetNumUnsent(), 0);
	Channel->bM_MapMismatch = false;
	Channel->M_ObjectFeed.Track(Delta);
	Channel->M_ObjectFeed.Finish(Delta, true);
	Objects.Offer(*Channel, Snapshot);
	TestEqual(TEXT("dropped after admission still gets baseline"), Channel->GetHostWorldRecords().GetNumUnsent(), 1);
	TestTrue(TEXT("gap deferred"), Channel->M_ClientObjects.DeferGap(Delta));
	Channel->M_ClientObjects.RecordApplied({Delta.Address.Key(), Delta.Body[0]}, 2);
	TestEqual(TEXT("baseline closes gap"), Channel->M_ClientObjects.Waiting(), 0);

	FRTSNetEvent Trigger;
	Trigger.Type = ERTSNetEventType::ProbeA;
	Trigger.Address.Id = 42;
	Trigger.Size = 4;
	Trigger.StampMs = 100;
	Channel->M_EventFrame.StampMs = Trigger.StampMs;
	Channel->M_ObjectFeed.bInitial = false;
	Channel->M_Collected.Init(Trigger, FRTSNetEventSender::MaxWaiting + 1);
	Channel->M_Collected[0].Type = ERTSNetEventType::Death;
	Trigger.Type = ERTSNetEventType::Death;
	Channel->M_Collected.Add(Trigger);
	Channel->StageCollected();
	TestTrue(TEXT("reset reachable through collector"), Channel->M_EventSender.NeedsReset()
		&& Channel->M_Collected.Num() == 1);
	Channel->M_ObjectFeed.Track(Delta);
	Channel->M_ObjectFeed.Dirty.Add(TPair<FObjectKey, uint8>(FObjectKey(Second), Delta.Body[0]));
	Channel->PrepareEventReset();
	Objects.Offer(*Channel, Snapshot);
	TestTrue(TEXT("reset preserves dirty work without replaying reliable tombstones"),
		Channel->M_ObjectFeed.Dirty.Num() == 1 && Channel->M_ObjectFeed.InFlight.IsEmpty()
		&& Channel->GetHostWorldRecords().GetNumUnsent() == 1);
	Channel->StageCollected();
	TestTrue(TEXT("only deaths survive, reliable baseline preserved"), not Channel->M_ObjectFeed.bInitial
		&& Channel->M_Collected.Num() == 1 && Channel->M_EventSender.Waiting() == 1);
	Channel->bM_WaitsForEventReset = false;
	Channel->StageCollected();
	TestTrue(TEXT("resume retained deaths"), Channel->M_Collected.IsEmpty() && Channel->M_EventSender.Waiting() == 2);

	const FRTSNetSquadSlotId Slot{3, 2};
	auto* const HostChannel = World->SpawnActor<ARTSNetStateChannel>(Params);
	auto* const Early = World->SpawnActor<ASquadUnit>(Params);
	auto* const Partner = World->SpawnActor<ASquadUnit>(Params);
	if (TestNotNull(TEXT("host channel"), HostChannel) && TestNotNull(TEXT("early soldier"), Early)
		&& TestNotNull(TEXT("swap partner"), Partner))
	{
		HostChannel->bM_IsHostSide = true;
		HostChannel->bM_EventsEnabled = true;
		auto* const PreviousDriver = World->GetNetDriver();
		World->SetNetDriver(NewObject<UIpNetDriver>());
		auto& Records = HostChannel->M_HostWorldRecords;
		FRTSNetObjectStates::FSnapshot Noted;
		Noted.Actor = Early;
		Noted.Record.Address = FRTSNetAddress{Slot.ToUnitId().Value, ERTSNetAddressKind::Soldier}.Key();
		Noted.Record.Version = 1;
		Noted.Record.Body.Init(1, sizeof(uint32) + sizeof(uint16));
		const auto Facets = {ERTSNetFacet::SoldierWeapon, ERTSNetFacet::Parachute, ERTSNetFacet::Garrison};
		for (const auto Facet : Facets)
		{
			Noted.Record.Facet = uint8(Facet);
			TestFalse(TEXT("living soldier without a slot waits"), Objects.Offer(*HostChannel, Noted));
		}

		auto& Host = HostChannel->M_HostSquads;
		auto& Roster = Host.GetRoster();
		FRTSNetRosterSquadKey Key;
		Key.NetId = 42;
		const auto SquadId = Roster.AddSquad(Key, 1, 0.);
		TArray<uint8> Bytes;
		const auto CheckWeapon = [&](ASquadUnit* Soldier, const TCHAR* Label)
		{
			FRTSNetSquadSlotId SentSlot;
			SentSlot.SquadId = SquadId;
			TestTrue(TEXT("soldier joins"),
				Roster.TryAddSoldier(SquadId, Soldier->GetClass()->GetPathName(), 0., SentSlot.Slot));
			TestTrue(TEXT("slot sent"), Roster.BuildMessage(Bytes, 0.));
			Host.M_EventSlots.Add(FObjectKey(Soldier), SentSlot);
			if (Soldier == Early)
			{
				Early->SetUnitDying();
				TestTrue(TEXT("body remains valid after death"), Noted.Actor.IsValid() && not Early->IsUnitAlive());
			}
			auto Weapon = Noted;
			Weapon.Actor = Soldier;
			Weapon.Record.Facet = uint8(ERTSNetFacet::SoldierWeapon);
			const TArray<uint8> NewWeapon = {'/', 'G', 'u', 'n'};
			Weapon.Record.Body = NewWeapon;
			const FRTSNetAddress Address{SentSlot.ToUnitId().Value, ERTSNetAddressKind::Soldier};
			TArray<FRTSNetWorldRecord> Sent;
			TestTrue(Label, Objects.Offer(*HostChannel, Weapon) && Records.BuildMessage(Bytes)
				&& FRTSNetWorldRecordWire::TryRead(Bytes.GetData(), Bytes.Num(), Sent) && Sent.Num() == 1
				&& Sent[0].Address == Address.Key() && Sent[0].Facet == uint8(ERTSNetFacet::SoldierWeapon)
				&& Sent[0].Body == NewWeapon);
			Host.M_EventSlots.Remove(FObjectKey(Soldier));
		};

		CheckWeapon(Early, TEXT("connected guest gets the dying soldier's weapon while its slot is sent"));
		++Noted.Record.Version; // Exercise a fresh note after losing the slot.
		for (const auto Facet : Facets)
		{
			Noted.Record.Facet = uint8(Facet);
			TestTrue(TEXT("dead soldier without a slot releases its note"), Objects.Offer(*HostChannel, Noted));
		}
		Noted.Record.Facet = uint8(ERTSNetFacet::SoldierWeapon);
		TestTrue(TEXT("soldier is removed"), Early->Destroy());
		TestTrue(TEXT("state is let go with the soldier"), Objects.Offer(*HostChannel, Noted));
		TestEqual(TEXT("nothing is sent after slot removal"), Records.GetNumUnsent(), 0);
		CheckWeapon(Partner, TEXT("only the partner's new weapon is sent"));
		World->SetNetDriver(PreviousDriver);
		Partner->Destroy();
		HostChannel->Destroy();
	}

	auto& Squads = Channel->M_ClientSquads;
	Squads.M_Table.AddSoldier(Slot, 0);
	auto& Soldier = Squads.M_Table.GetSoldier(0);
	Soldier.JoinedGeneration = 8;
	Soldier.Puppet = Puppet;
	Squads.ExpectDeath(Slot.ToUnitId().Value);
	Squads.M_RosterGeneration = 12;
	FRTSNetEvent Layout;
	Layout.Address = {Slot.ToUnitId().Value, ERTSNetAddressKind::Soldier};
	bool bLayoutExpected = false;
	TestNull(TEXT("generation zero predates the restored roster"),
		Channel->ResolveSoldier(Layout, bLayoutExpected, nullptr));
	Layout = Channel->CurrentOrderQuery(Layout.Address);
	TestTrue(TEXT("current roster resolves the restored layout"),
		Channel->ResolveSoldier(Layout, bLayoutExpected, nullptr) == Puppet);
	FRTSNetDeathLedger Ledger;
	TestFalse(TEXT("live puppet is not retired"), Ledger.IsSoldierDeathBody(*Puppet));
	Squads.RemovePuppet(Slot, &Ledger);
	TestTrue(TEXT("only the retained actor is retired"), Ledger.IsSoldierDeathBody(*Puppet)
		&& not Ledger.IsSoldierDeathBody(*First));
	Squads.M_Table.RemoveSoldier(Slot);
	Squads.M_RosterGeneration = 200;
	Squads.M_Table.AddSoldier(Slot, 0);
	Squads.M_Table.GetSoldier(0).JoinedGeneration = 200;
	FRTSNetEvent Death;
	Death.Type = ERTSNetEventType::Death;
	Death.Address = {Slot.ToUnitId().Value, ERTSNetAddressKind::Soldier};
	Death.Generation = 9;
	bool bExpected = false;
	TestTrue(TEXT("pre-reset death reaches old puppet beyond half wrap"),
		Channel->ResolveSoldier(Death, bExpected, &Ledger) == Puppet);
	Ledger.Begin(*Puppet, Death.Address);
	TestTrue(TEXT("playing body remains attributable"), Ledger.IsSoldierDeathBody(*Puppet));
	TestTrue(TEXT("retained stay consumed"), Ledger.Departed.IsEmpty());
	Squads.ExpectDeath(Slot.ToUnitId().Value);
	Squads.RemovePuppet(Slot, &Ledger);
	bExpected = true;
	TestTrue(TEXT("never-built slot gone even across half wrap"),
		not Channel->ResolveSoldier(Death, bExpected, &Ledger) && not bExpected);
	const FRTSNetAddress Unmapped{21, ERTSNetAddressKind::Pawn};
	TestFalse(TEXT("unopened GUID waits"), Ledger.MissingPawnIsGone(Unmapped));
	Ledger.ReleasePawn(Unmapped.Key(), Puppet);
	TestTrue(TEXT("released body retained across GUID removal"), Ledger.SeenPawns.FindRef(Unmapped.Id).Get() == Puppet
		&& not Ledger.MissingPawnIsGone({Unmapped.Id + 1, ERTSNetAddressKind::Pawn}));
	Ledger.SeenPawns.Add(Unmapped.Id, TWeakObjectPtr<AActor>());
	TestTrue(TEXT("closed unmapped GUID gone"), Ledger.MissingPawnIsGone(Unmapped));
	const FRTSNetAddress MissingRuntime{4000, ERTSNetAddressKind::Runtime};
	TestFalse(TEXT("runtime spawn may follow"), Ledger.MissingRuntimeIsGone(MissingRuntime));
	Ledger.Expect(MissingRuntime.Key());
	TestTrue(TEXT("runtime feed passed missing id"), Ledger.MissingRuntimeIsGone(MissingRuntime));
	const FRTSNetDressingBlock Dressing{4, 3, 123, 91, {521, ERTSNetAddressKind::Pawn}};
	Ledger.Expect(Dressing.Source.Key());
	Ledger.ShowOrHold(*First, Dressing);
	TestTrue(TEXT("wreck waits"), First->IsHidden());
	Ledger.Complete(Dressing.Source);
	TestTrue(TEXT("wreck revealed"), not First->IsHidden() && Ledger.Dressing.Contains(FObjectKey(First)));
	// A preview spawn is not a startup actor. Seed the receipt a validated map Death creates.
	FRTSNetMapActorKey PitKey;
	PitKey.ActorName = Third->GetName();
	ClientWorld.M_MapDeaths.Emplace(PitKey, TWeakObjectPtr<AActor>(Third));
	TestTrue(TEXT("collapse finishes before reliable removal"), Third->Destroy());
	ClientWorld.RemoveMapActor(*World, PitKey);
	TestTrue(TEXT("completed collapse is accounted once"), ClientWorld.GetStats().MapActorsRemoved == 1
		&& ClientWorld.GetRemovedMapActorKeys().Contains(PitKey) && ClientWorld.M_MapDeaths.IsEmpty());
	ClientWorld.RemoveMapActor(*World, PitKey);
	TestTrue(TEXT("consumed receipt cannot excuse another miss"), ClientWorld.GetStats().MapActorsNotFound == 2);
	Ledger.Complete(Unmapped);
	Ledger.ReleasePawn(Unmapped.Key(), Second);
	TestTrue(TEXT("release before tear-off marks the unresolved body for destruction"),
		Ledger.Stopped.Contains(FObjectKey(Second)));
	World->DestroyWorld(false);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetReviewBudgetTest, "RTS.Net.Events.ReservedBudget",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetReviewBudgetTest::RunTest(const FString&)
{
	FRTSNetSendBudget Budget;
	Budget.SetRate(90000., 60000., 900);
	TestTrue(TEXT("movement full"), Budget.TryTake(ERTSNetSendClass::Movement, 6000, true)
		== ERTSNetSendBudgetResult::Taken);
	TestTrue(TEXT("movement saturated"), Budget.TryTake(ERTSNetSendClass::Movement, 1, true)
		== ERTSNetSendBudgetResult::OverClassLimit);
	TestTrue(TEXT("event reserve usable"), Budget.TryTake(ERTSNetSendClass::Events, 900, true)
		== ERTSNetSendBudgetResult::Taken);
	return true;
}
#endif
