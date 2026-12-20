// Copyright (C) Bas Blokzijl - All rights reserved.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "RTS_Survival/Units/Squads/Net/RTSNetSoldierState.h"
#include "RTS_Survival/Game/Net/Events/RTSNetClientDeaths.h"
#include "RTS_Survival/Game/Net/Events/RTSNetHostEvents.h"
#include "RTS_Survival/Game/Net/Events/RTSNetStateSender.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetFacetFeedTest, "RTS.Net.Events.ObjectFeed",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetFacetFeedTest::RunTest(const FString&)
{
	FRTSNetEvent Event;
	Event.Address = {99, ERTSNetAddressKind::Map};
	Event.Type = ERTSNetEventType::Break;
	FRTSNetEventBytes Writer(Event);
	Writer.Put(uint8(ERTSNetFacet::Stage));
	Writer.Put(1, 2);
	Writer.Put(3);
	const FRTSNetFacetKey Key{Event.Address.Key(), Event.Body[0]};
	FRTSNetObjectFeed Feed;
	TestTrue(TEXT("join owes full state"), Feed.Needs(Key, 1));
	Feed.Track(Event);
	TestFalse(TEXT("unacked delta holds full state"), Feed.Needs(Key, 1));
	Feed.Finish(Event, true);
	TestTrue(TEXT("admission does not replace reliable state"), Feed.Needs(Key, 1));
	Event.Body[1] = 2;
	Feed.Track(Event);
	Feed.Finish(Event, false);
	TestTrue(TEXT("expiry leaves record due"), Feed.Needs(Key, 2));
	FRTSNetClientObjectStates Client;
	TestTrue(TEXT("hold across gap"), Client.DeferGap(Event));
	Event.Body[1] = 1;
	TestTrue(TEXT("first delta"), not Client.DeferGap(Event) && Client.Accept(Event));
	Event.Body[1] = 2;
	TestTrue(TEXT("gap closed"), not Client.DeferGap(Event) && Client.Accept(Event));
	TestFalse(TEXT("duplicate version"), Client.Accept(Event));
	Event.Body[1] = 1;
	TestFalse(TEXT("older delta"), Client.Accept(Event));
	TestTrue(TEXT("wrap"), FRTSNetFacetKey::Newer(0, MAX_uint16));
	TestFalse(TEXT("before wrap"), FRTSNetFacetKey::Newer(MAX_uint16, 0));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetFacetBoundsTest, "RTS.Net.Events.FacetBounds",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetFacetBoundsTest::RunTest(const FString&)
{
	FRTSNetWorldRecord Record;
	Record.Address = FRTSNetAddress{33, ERTSNetAddressKind::Soldier}.Key();
	Record.Generation = 250;
	Record.Version = 123;
	Record.Facet = uint8(ERTSNetFacet::SoldierWeapon);
	Record.Body.Init(1, FRTSNetWorldRecordWire::MaxBodyBytes);
	FRTSNetHostWorldRecords Feed;
	Feed.ExpectDeath(Record.Address);
	TestTrue(TEXT("marker precedes roster removal"), Feed.HasPendingSoldierDeaths());
	TArray<uint8> TooSmall;
	TestFalse(TEXT("marker held"), Feed.BuildMessage(TooSmall, 2));
	TestTrue(TEXT("roster still waits"), Feed.HasPendingSoldierDeaths());
	Feed.AddObjectState(Record);
	Record.Body.Add(1);
	Feed.AddObjectState(Record);
	TestEqual(TEXT("oversized refused"), Feed.GetNumUnsent(), 2);
	TArray<uint8> Message;
	TArray<FRTSNetWorldRecord> Decoded;
	TestTrue(TEXT("marker and 800 byte state fit"), Feed.BuildMessage(Message));
	TestFalse(TEXT("roster can follow"), Feed.HasPendingSoldierDeaths());
	TestTrue(TEXT("ordered marker then state"), FRTSNetWorldRecordWire::TryRead(Message.GetData(), Message.Num(), Decoded)
		&& Decoded.Num() == 2 && Decoded[0].Kind == ERTSNetWorldRecordKind::DeathExpected
		&& Decoded[1].Generation == Record.Generation && Decoded[1].Body.Num() == FRTSNetWorldRecordWire::MaxBodyBytes);
	Message[0] = 5;
	TestFalse(TEXT("old world"), FRTSNetWorldRecordWire::TryRead(Message.GetData(), Message.Num(), Decoded));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetDeathOrderingTest, "RTS.Net.Events.Departures",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetDeathOrderingTest::RunTest(const FString&)
{
	const FRTSNetAddress Address{33, ERTSNetAddressKind::Soldier};
	FRTSNetDeparture First;
	First.Address = Address;
	First.Since = 254;
	First.Until = 257;
	const int64 Late = FRTSNetRosterGeneration::FromWire(0, 266);
	TestTrue(TEXT("departed before wrap"), First.Matches(Address, Late));
	TestFalse(TEXT("reinforcement"), First.Matches(Address, 257));
	TestFalse(TEXT("older occupant"), First.Matches(Address, 253));
	TestFalse(TEXT("other slot"), First.Matches({34, ERTSNetAddressKind::Soldier}, Late));
	FRTSNetDeathLedger Ledger;
	Ledger.Expect(42);
	TestTrue(TEXT("record first"), Ledger.Expected.Contains(42));
	Ledger.Complete({10, ERTSNetAddressKind::Runtime});
	Ledger.Expect(42);
	TestTrue(TEXT("event first"), Ledger.Expected.IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetDressingTest, "RTS.Net.Events.Dressing",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetDressingTest::RunTest(const FString&)
{
	const FRTSNetDressingBlock Block{4, 3, 0x1234, 91, {521, ERTSNetAddressKind::Pawn}};
	TArray<uint8> Extra = {9, 8};
	TestTrue(TEXT("append"), FRTSNetWreckWire::Pack(Block, Extra));
	FRTSNetDressingBlock Copy;
	TestEqual(TEXT("preserve component looks"), FRTSNetWreckWire::Read(Extra, Copy), 2);
	TestEqual(TEXT("source"), Copy.Source.Key(), Block.Source.Key());
	TestEqual(TEXT("seed"), Copy.Seed, Block.Seed);
	TestEqual(TEXT("variant"), Copy.Variant, Block.Variant);
	Extra.Last() = MAX_uint8;
	TestEqual(TEXT("invalid size"), FRTSNetWreckWire::Read(Extra, Copy), INDEX_NONE);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetIdOrderTest, "RTS.Net.Events.MapOrder",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetIdOrderTest::RunTest(const FString&)
{
	TArray<FString> First = {TEXT("b:tree"), TEXT("a:spline#1"), TEXT("a:spline#0")};
	TArray<FString> Second = First;
	Second.Swap(0, 1);
	const uint32 Expected = FRTSNetMapIds::SortAndHash(First);
	TestEqual(TEXT("enumeration order"), FRTSNetMapIds::SortAndHash(Second), Expected);
	TestTrue(TEXT("same ids"), First == Second);
	Second.Add(TEXT("a:tree"));
	TestTrue(TEXT("extra actor"), FRTSNetMapIds::SortAndHash(Second) != Expected);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetPollTest, "RTS.Net.Events.StatePoll",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetPollTest::RunTest(const FString&)
{
	FRTSNetEvent Event;
	Event.Type = ERTSNetEventType::SoldierState;
	Event.Address = {33, ERTSNetAddressKind::Soldier};
	FRTSNetEventBytes Writer(Event);
	Writer.Put(0x84);
	Writer.Put(254);
	Writer.Put(0x90);
	Writer.Put(2);
	TestTrue(TEXT("seat after yaw"), FRTSNetStateSender::Seated(Event));
	FRTSNetStateSender Sender;
	FRTSNetEventStats Stats;
	FRTSNetMoveBatchWriter Batch;
	auto Stage = [&](const uint32 Stamp)
	{
		FRTSNetEventFrame Frame;
		Frame.StampMs = Stamp;
		Sender.Prepare(Frame);
		Batch.Begin(1, Stamp, 1, Event.BatchKind());
		Batch.TryAppendRosterGeneration(1);
		return Sender.Stage(Event.BatchKind(), Batch);
	};
	TestTrue(TEXT("initial dirty"), Sender.Set(Event) && Stage(100));
	Sender.Commit(1, Stats);
	FRTSNetAckedBatches Ack;
	Ack.Num = 1;
	Ack.BatchNumbers[0] = 1;
	Sender.NoteBatchesAcked(Ack);
	Event.Body[1] = 1;
	TestTrue(TEXT("small yaw across zero"), Sender.Set(Event) && not Stage(200));
	for (uint8 Yaw = 3; Yaw < 13; ++Yaw)
	{
		Event.Body[1] = Yaw;
		Sender.Set(Event);
	}
	TestFalse(TEXT("coalesced"), Stage(199));
	TestTrue(TEXT("latest at 100ms"), Stage(200));
	const auto& Payload = Batch.GetPayload();
	TestTrue(TEXT("latest yaw"), Payload.Num() >= 3 && Payload[Payload.Num() - 3] == Event.Body[1]);
	Sender.Commit(2, Stats);
	Ack.BatchNumbers[0] = 2;
	Sender.NoteBatchesAcked(Ack);
	Event.Body[1] = 8;
	Event.StampMs = 1199;
	TestTrue(TEXT("fine turn still coalesced"), Sender.Set(Event) && not Stage(1199));
	Event.StampMs = 1200;
	TestTrue(TEXT("last four yaw steps converge"), Sender.Set(Event) && Stage(1200));
	return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetIdleStanceTest, "RTS.Net.Events.IdleStance",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetIdleStanceTest::RunTest(const FString&)
{
	FRTSNetSoldierState State;
	constexpr uint8 Standing = 0;
	constexpr uint8 Crouch = 1;
	const uint8 Crouching[] = {Crouch};
	const uint8 Upright[] = {Standing};
	TestFalse(TEXT("no stance before first update"), State.bReceived);
	TestTrue(TEXT("packed crouch"), State.Unpack(MakeArrayView(Crouching)) && State.Word() == Crouch);
	TestTrue(TEXT("standing supersedes crouch"), State.Unpack(MakeArrayView(Upright))
		&& State.bReceived && State.Word() == Standing);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetAimPollRetryTest, "RTS.Net.Events.SmallTurnPollRetry",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetAimPollRetryTest::RunTest(const FString&)
{
	FRTSNetStateSender Sender;
	FRTSNetEventStats Stats;
	FRTSNetEvent Event;
	Event.Type = ERTSNetEventType::SoldierState;
	Event.Address = {1281, ERTSNetAddressKind::Soldier};
	Event.Size = 2;
	Event.Body[0] = FRTSNetSoldierState::Aim;
	uint64 Cached = 0;
	const auto Poll = [&](const uint32 Stamp, const uint8 Yaw)
	{
		Sender.BeginPoll(Stamp);
		Event.Body[1] = Yaw;
		if (not Sender.SetShortState(Event, Cached))
		{
			return false;
		}
		FRTSNetEventFrame Frame;
		Frame.StampMs = Stamp;
		Sender.Prepare(Frame);
		FRTSNetMoveBatchWriter Batch;
		Batch.Begin(1, Stamp, 1, Event.BatchKind());
		Batch.TryAppendRosterGeneration(1);
		return Sender.Stage(Event.BatchKind(), Batch);
	};
	TestTrue(TEXT("Initial aim"), Poll(100, 0xfd));
	Sender.Commit(1, Stats);
	FRTSNetAckedBatches Ack;
	Ack.Num = 1;
	Ack.BatchNumbers[0] = 1;
	Sender.NoteBatchesAcked(Ack);
	TestFalse(TEXT("Small turn coalesced"), Poll(200, 0xfe));
	TestFalse(TEXT("Hold below deadline"), Poll(1000, 0xfe));
	TestTrue(TEXT("Unchanged final aim eventually sent"), Poll(1100, 0xfe));
	Sender.Commit(2, Stats);
	Ack.BatchNumbers[0] = 2;
	Sender.NoteBatchesAcked(Ack);
	TestFalse(TEXT("Settled angle stays quiet"), Poll(1200, 0xfe));
	Sender.Restart();
	TestEqual(TEXT("No old row survives a restart"), Sender.Waiting(), 0);
	Cached = 0;
	TestTrue(TEXT("Living source is read again"), Poll(1300, 0xfe));
	Sender.Commit(3, Stats);
	Sender.NoteBatchesAcked(Ack);
	TestEqual(TEXT("Late ACK of the old row confirms nothing"), Sender.Waiting(), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetCrewResendTest, "RTS.Net.Events.CrewResend",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetCrewResendTest::RunTest(const FString&)
{
	FRTSNetStateSender Sender;
	FRTSNetEventStats Stats;
	FRTSNetEvent Event;
	Event.Type = ERTSNetEventType::SoldierState;
	Event.Address = {97, ERTSNetAddressKind::Soldier};
	const auto Stage = [&](const uint32 Stamp)
	{
		FRTSNetEventFrame Frame;
		Frame.StampMs = Stamp;
		Sender.Prepare(Frame);
		FRTSNetMoveBatchWriter Batch;
		Batch.Begin(1, Stamp, 1, Event.BatchKind());
		Batch.TryAppendRosterGeneration(1);
		return Sender.Stage(Event.BatchKind(), Batch);
	};
	const uint8 Waiting[] = {0x80, 0x80, 0x22};
	const uint8 Reloading[] = {0x88, 0x2F, 0x80, 0x22};
	Event.Size = uint8(sizeof(Waiting));
	FMemory::Memcpy(Event.Body, Waiting, sizeof(Waiting));
	TestTrue(TEXT("crew assignment"), Sender.Set(Event) && Stage(100));
	Sender.Commit(1, Stats);
	TestTrue(TEXT("unchanged crew retried after loss"), Sender.Set(Event) && Stage(200));
	Sender.Commit(2, Stats);
	Event.Size = uint8(sizeof(Reloading));
	FMemory::Memcpy(Event.Body, Reloading, sizeof(Reloading));
	TestTrue(TEXT("new reload"), Sender.Set(Event) && Stage(300));
	Sender.Commit(3, Stats);
	FRTSNetAckedBatches Ack;
	Ack.Num = 1;
	Ack.BatchNumbers[0] = 2;
	Sender.NoteBatchesAcked(Ack);
	TestTrue(TEXT("older acknowledgement cannot cancel reload"), Stage(400));
	Sender.Commit(4, Stats);
	Ack.BatchNumbers[0] = 4;
	Sender.NoteBatchesAcked(Ack);
	TestFalse(TEXT("latest acknowledgement stops retries"), Stage(500));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetLookCadenceTest, "RTS.Net.Events.LookCadence",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetLookCadenceTest::RunTest(const FString&)
{
	FRTSNetStateSender Sender;
	FRTSNetEventStats Stats;
	FRTSNetEvent Event;
	Event.Type = ERTSNetEventType::Look;
	Event.Address = {42, ERTSNetAddressKind::Pawn};
	FRTSNetEventBytes Writer(Event);
	Writer.Put(128);
	Writer.Put(2);
	Writer.Put(4);
	Writer.Put(2);
	Writer.Put(100);
	Writer.Put(8, 2);
	auto Offer = [&](const uint32 Stamp)
	{
		Event.StampMs = Stamp;
		if (not Sender.Set(Event))
		{
			AddError(TEXT("invalid timer"));
			return false;
		}
		FRTSNetEventFrame Frame;
		Frame.StampMs = Stamp;
		Sender.Prepare(Frame);
		FRTSNetMoveBatchWriter Batch;
		Batch.Begin(1, Stamp, 1, Event.BatchKind());
		return Sender.Stage(Event.BatchKind(), Batch);
	};
	TestTrue(TEXT("start"), Offer(100));
	Sender.Commit(1, Stats);
	FRTSNetAckedBatches Ack;
	Ack.Num = 1;
	Ack.BatchNumbers[0] = 1;
	Sender.NoteBatchesAcked(Ack);
	++Event.Body[4];
	TestFalse(TEXT("predict between checks"), Offer(1099));
	TestTrue(TEXT("one second check"), Offer(1100));
	Sender.Commit(2, Stats);
	Event.Body[5] = 0;
	TestTrue(TEXT("stop interrupts timer"), Offer(1101));
	Sender.Forget(Event.Address);
	TestEqual(TEXT("removed target"), Sender.Waiting(), 0);
	return true;
}
#endif
