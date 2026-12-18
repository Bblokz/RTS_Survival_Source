// Copyright (C) Bas Blokzijl - All rights reserved.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "RTS_Survival/Game/Net/Events/RTSNetClientEvents.h"
#include "RTS_Survival/Game/Net/Events/RTSNetHostEvents.h"
#include "RTS_Survival/Game/Net/Events/RTSNetPackageInterfaces.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"

namespace RTSNetDeliveryTestsPrivate
{
	FRTSNetEvent Probe(const ERTSNetEventType Type, const uint32 Stamp = 1000)
	{
		FRTSNetEvent Event;
		Event.Type = Type;
		Event.Address.Id = 42;
		Event.StampMs = Stamp;
		Event.Size = 4;
		return Event;
	}

	FRTSNetAckedBatches Ack(const uint16 Number)
	{
		FRTSNetAckedBatches Result;
		Result.Num = 1;
		Result.BatchNumbers[0] = Number;
		return Result;
	}

	ERTSNetEventRead Deliver(FRTSNetClientEvents& Client, const FRTSNetEvent& Event, const FRTSNetEventPlayout& View)
	{
		FRTSNetBatchHeader Header;
		Header.HostStampMs = Event.StampMs;
		Header.EntryCount = 1;
		Header.EntryKind = uint8(Event.BatchKind());
		uint8 Bytes[FRTSNetEventWire::MaxEntryBytes + 1] = {};
		const int32 Prefix = FRTSNetEventWire::HasGeneration(Event.BatchKind()) ? 1 : 0;
		const int32 Length = FRTSNetEventWire::Write(Event, Event.StampMs, Bytes + Prefix);
		return Client.Receive(Header, MakeArrayView(Bytes, Length + Prefix), View, 0);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetEventSenderTest, "RTS.Net.Events.Sender",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetEventSenderTest::RunTest(const FString& Parameters)
{
	using namespace RTSNetDeliveryTestsPrivate;
	FRTSNetEventSender Sender;
	FRTSNetMoveBatchWriter Writer;
	FRTSNetEventFrame Frame;
	const auto Stage = [&](const uint32 Stamp)
	{
		Frame.StampMs = Stamp;
		Frame.Frame = Stamp;
		Sender.BeginFrame(Frame);
		Writer.Begin(1, Stamp, 1, ERTSNetBatchEntryKind::Events);
		Writer.TryAppendRosterGeneration(0);
		return Sender.Stage(ERTSNetPriority::Assured, Writer);
	};
	TestEqual(TEXT("minimum"), Frame.RetryMs(0), 60u);
	TestEqual(TEXT("mean"), Frame.RetryMs(.1), 180u);
	TestEqual(TEXT("maximum"), Frame.RetryMs(1), 400u);
	Sender.Add(Probe(ERTSNetEventType::ProbeA));
	TestTrue(TEXT("staged but refused"), Stage(1000));
	TestTrue(TEXT("still due"), Stage(1010));
	Sender.Commit(1);
	TestFalse(TEXT("distinct frames"), Stage(1010));
	TestTrue(TEXT("eager"), Stage(1020));
	Sender.Commit(2);
	TestFalse(TEXT("wait"), Stage(1079));
	TestTrue(TEXT("retry"), Stage(1080));
	Sender.Commit(3);
	Sender.NoteBatchesAcked(Ack(2));
	TestFalse(TEXT("any copy acknowledges"), Stage(1200));
	Sender.Add(Probe(ERTSNetEventType::ProbeTimed));
	TestTrue(TEXT("timed first"), Stage(1300));
	Sender.Commit(4);
	Sender.NoteBatchesAcked(Ack(4));
	TestTrue(TEXT("early ack still doubles"), Stage(1310));
	Sender.Commit(5);
	TestFalse(TEXT("done"), Stage(1320));
	Sender.Add(Probe(ERTSNetEventType::ProbeU));
	Sender.Add(Probe(ERTSNetEventType::ProbeTimed));
	TestFalse(TEXT("both expired"), Stage(5001));
	TestEqual(TEXT("expiration count"), Sender.Stats.Expired, int64(2));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetEventBoundsTest, "RTS.Net.Events.Bounds",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetEventBoundsTest::RunTest(const FString& Parameters)
{
	using namespace RTSNetDeliveryTestsPrivate;
	FRTSNetEventSender Sender;
	const auto Event = Probe(ERTSNetEventType::Death);
	for (int32 Index = 0; Index < Sender.MaxWaiting; ++Index)
	{
		Sender.Add(Event);
	}
	FRTSNetMoveBatchWriter Writer;
	FRTSNetEventFrame Frame;
	Frame.StampMs = 70000;
	Sender.BeginFrame(Frame);
	Writer.Begin(1, Frame.StampMs, 1, ERTSNetBatchEntryKind::Events);
	Writer.TryAppendRosterGeneration(0);
	TestTrue(TEXT("late deaths stay"), Sender.Stage(ERTSNetPriority::Assured, Writer));
	TestEqual(TEXT("sequence cap"), Writer.GetNumEntries(), 24);
	TestFalse(TEXT("4097"), Sender.Add(Event));
	TestTrue(TEXT("reset requested"), Sender.NeedsReset());
	Sender.Reset();
	TestEqual(TEXT("reset"), Sender.Waiting(), 0);
	FRTSNetEventWindow Window;
	TestTrue(TEXT("wrap"), Window.Accept(65535) && Window.Accept(1) && Window.Accept(0));
	TestFalse(TEXT("double"), Window.Accept(65535));
	TestTrue(TEXT("advance"), Window.Accept(2047));
	TestFalse(TEXT("old"), Window.Accept(65535));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetEventPlayoutTest, "RTS.Net.Events.Playout",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetEventPlayoutTest::RunTest(const FString& Parameters)
{
	using namespace RTSNetDeliveryTestsPrivate;
	FRTSNetClientEvents Client;
	bool bWait = true;
	TArray<uint32> Played;
	const auto Resolve = [&](const FRTSNetEvent& Event)
	{
		return FRTSNetEventTarget{nullptr, bWait && Event.Generation == 7, false, true};
	};
	const auto Play = [&](const FRTSNetEvent& Event, AActor*, const float Late, const bool bEndOnly)
	{
		Played.Add(Event.StampMs);
		TestTrue(TEXT("full late death"), Event.Type != ERTSNetEventType::Death || (Late > .4f && not bEndOnly));
		TestTrue(TEXT("expired A only applies state"), Event.Type != ERTSNetEventType::ProbeTimed || bEndOnly);
	};
	FRTSNetEventPlayout View{.9, Resolve, Play};
	auto Death = Probe(ERTSNetEventType::Death);
	Death.Address = FRTSNetAddress{98, ERTSNetAddressKind::Soldier};
	Death.Generation = 7;
	TestTrue(TEXT("hold"), Deliver(Client, Death, View) == ERTSNetEventRead::Ok);
	Deliver(Client, Death, View);
	TestEqual(TEXT("dedup"), Client.Duplicates, int64(1));
	Deliver(Client, Probe(ERTSNetEventType::ProbeU, 1200), View);
	Deliver(Client, Probe(ERTSNetEventType::ProbeU, 1100), View);
	Deliver(Client, Probe(ERTSNetEventType::ProbeU, 500), View);
	Client.Draw(View);
	TestTrue(TEXT("stale U only"), Played.IsEmpty() && Client.Expired == 1);
	View.RenderSeconds = 1.2;
	Client.Draw(View);
	TestTrue(TEXT("ordered"), Played.Num() == 2 && Played[0] == 1100 && Played[1] == 1200);
	View.RenderSeconds = 3.8;
	Client.Draw(View);
	TestEqual(TEXT("known death still held"), Client.Pending(), 1);
	bWait = false;
	Client.Draw(View);
	TestEqual(TEXT("released late"), Played.Num(), 3);
	auto Timed = Probe(ERTSNetEventType::ProbeTimed);
	Timed.Sequence = 1;
	Deliver(Client, Timed, View);
	View.RenderSeconds = 7;
	Client.Draw(View);
	Death.Sequence = 2;
	Deliver(Client, Death, View);
	Client.Reset(View);
	TestTrue(TEXT("epoch flush"), Played.Num() == 5 && Client.Pending() == 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetEventHoldCapacityTest, "RTS.Net.Events.HoldCapacity",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetEventHoldCapacityTest::RunTest(const FString& Parameters)
{
	using namespace RTSNetDeliveryTestsPrivate;
	FRTSNetClientEvents Client;
	bool bWait = true;
	const auto Resolve = [&](const FRTSNetEvent&)
	{
		return FRTSNetEventTarget{nullptr, bWait, false};
	};
	int32 Played = 0;
	const auto Play = [&](const FRTSNetEvent&, AActor*, float, bool)
	{
		++Played;
	};
	const FRTSNetEventPlayout View{1, Resolve, Play};
	auto Event = Probe(ERTSNetEventType::ProbeA);
	for (int32 Index = 0; Index < Client.MaxHeld; ++Index)
	{
		Event.Sequence = uint16(Index);
		Deliver(Client, Event, View);
	}
	++Event.Sequence;
	TestTrue(TEXT("no ack"), Deliver(Client, Event, View) == ERTSNetEventRead::Full);
	bWait = false;
	Client.Draw(View);
	TestTrue(TEXT("retry"), Deliver(Client, Event, View) == ERTSNetEventRead::Ok);
	Client.Draw(View);
	TestEqual(TEXT("no dedup on refusal"), Played, Client.MaxHeld + 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetEventLatestWinsTest, "RTS.Net.Events.LatestWins",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetEventLatestWinsTest::RunTest(const FString& Parameters)
{
	using namespace RTSNetDeliveryTestsPrivate;
	FRTSNetStateSender Sender;
	FRTSNetEventStats Stats;
	FRTSNetEventFrame Frame;
	FRTSNetMoveBatchWriter Writer;
	auto Event = Probe(ERTSNetEventType::Look);
	Event.Body[0] = 1;
	Event.Size = 3;
	const auto Stage = [&](const uint32 Stamp)
	{
		Frame.StampMs = Stamp;
		Sender.Prepare(Frame);
		Writer.Begin(1, Stamp, 0, ERTSNetBatchEntryKind::Look);
		return Sender.Stage(ERTSNetBatchEntryKind::Look, Writer);
	};
	Sender.Set(Event);
	TestTrue(TEXT("new client"), Stage(1000));
	Sender.Commit(1, Stats);
	for (uint8 Health = 1; Health <= 10; ++Health)
	{
		Event.Body[1] = Health;
		Sender.Set(Event);
	}
	Sender.NoteBatchesAcked(Ack(1));
	TestFalse(TEXT("10 Hz"), Stage(1099));
	TestTrue(TEXT("coalesced"), Stage(1100) && Writer.GetNumEntries() == 1
		&& Writer.GetPayload().Num() >= 2 && Writer.GetPayload().Last(1) == 10);
	Sender.Commit(2, Stats);
	Sender.ReleaseBatchSlot(258);
	Sender.NoteBatchesAcked(Ack(2));
	TestTrue(TEXT("old ack refused"), Stage(1200));
	Sender.Commit(3, Stats);
	Sender.NoteBatchesAcked(Ack(3));
	TestFalse(TEXT("clean"), Stage(1400));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetEventAck250Test, "RTS.Net.Events.Ack250",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetEventAck250Test::RunTest(const FString& Parameters)
{
	FRTSNetSentBatchRing Ring;
	FRTSNetAckReceiver Receiver;
	FRTSNetAckedBatches Acked;
	for (int32 Batch = 0; Batch < 1000; ++Batch)
	{
		const double Now = Batch / 250.0;
		Receiver.NoteBatchReceived(Ring.NoteSent(Now, 80));
		if (Batch % 25 == 24)
		{
			Ring.NoteAck(Receiver.MakeMessage(), Now, Acked);
			Receiver.NoteReported();
		}
	}
	TestEqual(TEXT("all confirmed"), Ring.GetNumAcked(), int64(1000));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetEventRelevanceTest, "RTS.Net.Events.Relevance",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetEventRelevanceTest::RunTest(const FString& Parameters)
{
	using namespace RTSNetDeliveryTestsPrivate;
	FRTSNetEventFilter Filter;
	FRTSNetAudibility Sound;
	const auto Burst = Probe(ERTSNetEventType::ProbeU);
	FVector Ear(33000, 0, 0);
	TestFalse(TEXT("too far"), Filter.Relevant(Burst, Sound, &Ear));
	Sound.Aim = Ear;
	TestTrue(TEXT("near aim"), Filter.Relevant(Burst, Sound, &Ear));
	Sound.Aim = FVector::ZeroVector;
	TestTrue(TEXT("exit margin"), Filter.Relevant(Burst, Sound, &Ear));
	Ear.X = 37000;
	TestFalse(TEXT("past margin"), Filter.Relevant(Burst, Sound, &Ear));
	TestTrue(TEXT("A always"), Filter.Relevant(Probe(ERTSNetEventType::Death), Sound, &Ear));
	TestNull(TEXT("no world"), FRTSNetHostEvents::Find(nullptr));
	return true;
}
#endif
