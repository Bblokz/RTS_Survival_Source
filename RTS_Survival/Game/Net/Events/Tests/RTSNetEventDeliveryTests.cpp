// Copyright (C) Bas Blokzijl - All rights reserved.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "RTS_Survival/Game/Net/Events/RTSNetClientEvents.h"
#include "RTS_Survival/Game/Net/Events/RTSNetHostEvents.h"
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
		Bytes[0] = Event.Generation;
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetBurstGenerationTest, "RTS.Net.Events.BurstGeneration",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetBurstGenerationTest::RunTest(const FString&)
{
	FRTSNetEventSender Sender;
	FRTSNetEvent Burst;
	Burst.Address = {98, ERTSNetAddressKind::Soldier};
	Burst.Size = 6;
	Burst.Body[1] = 1;
	Burst.StampMs = 1000;
	Burst.Generation = 7;
	TestTrue(TEXT("old trigger"), Sender.Add(Burst));
	Burst.Generation = 8;
	TestTrue(TEXT("new trigger"), Sender.Add(Burst));
	FRTSNetEventFrame Frame;
	Frame.StampMs = 1010;
	Frame.Generation = 8;
	Sender.BeginFrame(Frame);
	FRTSNetMoveBatchWriter Writer;
	for (uint8 Generation : {uint8(7), uint8(8)})
	{
		TestEqual(TEXT("original slots"), Sender.BatchGeneration(ERTSNetPriority::Burst), Generation);
		Writer.Begin(Generation, Frame.StampMs, 1, ERTSNetBatchEntryKind::Events);
		Writer.TryAppendRosterGeneration(Generation);
		TestTrue(TEXT("independent batch"), Sender.Stage(ERTSNetPriority::Burst, Writer));
		Sender.Commit(Generation);
	}
	TestEqual(TEXT("one entry per trigger"), Sender.Stats.Entries[uint8(ERTSNetEventType::TraceBurst)], int64(2));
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetLookBeforeRosterTest, "RTS.Net.Events.LookBeforeRoster",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetLookBeforeRosterTest::RunTest(const FString& Parameters)
{
	using namespace RTSNetDeliveryTestsPrivate;
	FRTSNetClientEvents Client;
	bool bJoined = false;
	int32 Applied = 0;
	constexpr uint8 SendingGeneration = 7;
	const auto Resolve = [&](const FRTSNetEvent& Event)
	{
		const bool bGone = Event.Generation != SendingGeneration;
		return FRTSNetEventTarget{nullptr, not bGone && not bJoined, bGone, not bGone};
	};
	const auto Play = [&](const FRTSNetEvent&, AActor*, float, bool)
	{
		++Applied;
	};
	FRTSNetEventPlayout View{1.1, Resolve, Play};
	auto Look = Probe(ERTSNetEventType::Look);
	Look.Address = FRTSNetAddress{98, ERTSNetAddressKind::Soldier};
	Look.Size = 3;
	Look.Generation = SendingGeneration;
	Look.Body[1] = 160;
	for (uint8 Mask = 1; Mask <= 2; ++Mask)
	{
		Look.Body[0] = Mask;
		TestTrue(TEXT("admitted before roster"), Deliver(Client, Look, View) == ERTSNetEventRead::Ok);
	}
	Client.Draw(View);
	TestEqual(TEXT("both health fields wait"), Client.Pending(), 2);
	bJoined = true;
	Client.Draw(View);
	TestEqual(TEXT("both health fields applied"), Applied, 2);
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
	bWait = true;
	const auto AwaitAddress = [&](const FRTSNetEvent&)
	{
		return FRTSNetEventTarget{nullptr, bWait, false, false};
	};
	Deliver(Client, Death, View);
	TestEqual(TEXT("reset rejects replay"), Client.Pending(), 0);
	Death.Sequence = 3;
	FRTSNetEventPlayout PendingView{8.0, AwaitAddress, Play};
	Deliver(Client, Death, PendingView);
	PendingView.RenderSeconds = 20.0;
	Client.Draw(PendingView);
	TestEqual(TEXT("death before roster survives timeout"), Client.Pending(), 1);
	bWait = false;
	Client.Draw(PendingView);
	TestEqual(TEXT("death before roster plays once"), Played.Num(), 6);
	auto Burst = Probe(ERTSNetEventType::TraceBurst, 20000);
	Burst.Body[1] = 1;
	Burst.Size = 6;
	TestTrue(TEXT("admit trace"), Deliver(Client, Burst, PendingView) == ERTSNetEventRead::Ok);
	TestTrue(TEXT("accept redundant packet"), Deliver(Client, Burst, PendingView) == ERTSNetEventRead::Ok);
	Client.Draw(PendingView);
	TestEqual(TEXT("one trigger despite redundancy"), Played.Num(), 7);

	bool bGone = false;
	const auto AwaitState = [&bGone](const FRTSNetEvent&)
	{
		return FRTSNetEventTarget{nullptr, not bGone, bGone, not bGone};
	};
	FRTSNetEventPlayout StateView{20., AwaitState, Play};
	auto Look = Probe(ERTSNetEventType::Look, 20000);
	Look.Size = 3;
	Look.Body[0] = 1;
	Look.Body[1] = 10;
	const int64 Before = Client.Unresolved;
	TestTrue(TEXT("admit unresolved health"), Deliver(Client, Look, StateView) == ERTSNetEventRead::Ok);
	Look.Body[1]++;
	Look.StampMs += 100;
	TestTrue(TEXT("replace held health"), Deliver(Client, Look, StateView) == ERTSNetEventRead::Ok);
	StateView.RenderSeconds = 22.;
	Client.Draw(StateView);
	TestEqual(TEXT("known load retains state"), Client.Pending(), 1);
	bGone = true;
	Client.Draw(StateView);
	TestEqual(TEXT("terminal address releases state"), Client.Pending(), 0);
	TestEqual(TEXT("count failed address once"), Client.Unresolved, Before + 1);
	bGone = false;
	Deliver(Client, Look, StateView);
	StateView.RenderSeconds = 60.;
	Client.Draw(StateView);
	TestEqual(TEXT("stalled load released"), Client.Pending(), 0);
	TestEqual(TEXT("stalled load reported"), Client.StalledStates, int64(1));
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
	for (int32 Frame = 0; Frame < 5; ++Frame)
	{
		Client.Draw(View);
	}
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
		Writer.TryAppendRosterGeneration(0);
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
	Sender.MarkAllDirty();
	TestTrue(TEXT("snapshot"), Stage(1500));
	Sender.Commit(4, Stats);
	TestTrue(TEXT("resend before ACK"), Stage(2500));
	Sender.Commit(5, Stats);
	Sender.NoteBatchesAcked(Ack(4));
	TestEqual(TEXT("earlier transmission confirms same revision"), Sender.Waiting(), 0);
	Event.Body[1]++;
	Sender.Set(Event);
	TestTrue(TEXT("changed again"), Stage(3000));
	Sender.Commit(6, Stats);
	Sender.NoteBatchesAcked(Ack(5));
	TestEqual(TEXT("stale resend cannot confirm new revision"), Sender.Waiting(), 1);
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetProtectedHoldTest, "RTS.Net.Events.ProtectedHold",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetProtectedHoldTest::RunTest(const FString&)
{
	using namespace RTSNetDeliveryTestsPrivate;
	FRTSNetClientEvents Client;
	bool bLoading = true;
	int32 Deaths = 0;
	int32 Breaks = 0;
	const auto Resolve = [&](const FRTSNetEvent& Event)
	{
		const bool bWait = bLoading && Event.Type != ERTSNetEventType::ProbeU;
		return FRTSNetEventTarget{nullptr, bWait, false, bWait};
	};
	const auto Play = [&](const FRTSNetEvent& Event, AActor*, float, bool bEndOnly)
	{
		Deaths += Event.Type == ERTSNetEventType::Death && not bEndOnly ? 1 : 0;
		Breaks += Event.Type == ERTSNetEventType::Break ? 1 : 0;
	};
	FRTSNetEventPlayout View{1., Resolve, Play};
	auto Wall = Probe(ERTSNetEventType::Break);
	Wall.Address.Kind = ERTSNetAddressKind::Map;
	Wall.Body[0] = uint8(ERTSNetFacet::Stage);
	Wall.Body[1] = 1;
	TestTrue(TEXT("map not ready"), Deliver(Client, Wall, View) == ERTSNetEventRead::Ok);
	auto Death = Probe(ERTSNetEventType::Death);
	for (int32 Index = 1; Index <= Client.MaxHeld + 1; ++Index)
	{
		Death.Sequence = uint16(Index);
		Death.Address.Id = Index + 1;
		TestTrue(TEXT("independent death hold"), Deliver(Client, Death, View) == ERTSNetEventRead::Ok);
	}
	TestTrue(TEXT("ordinary traffic"), Deliver(Client, Probe(ERTSNetEventType::ProbeU), View) == ERTSNetEventRead::Ok);
	View.RenderSeconds = 61.;
	Client.Draw(View);
	bLoading = false;
	Client.Draw(View);
	TestTrue(TEXT("bounded deaths first"), Deaths == 64 && Breaks == 0);
	for (int32 Frame = 0; Frame < 5; ++Frame)
	{
		Client.Draw(View);
	}
	TestTrue(TEXT("late death and Break drain"), Deaths == Client.MaxHeld + 1 && Breaks == 1 && Client.Pending() == 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetRuntimeBreakTest, "RTS.Net.Events.RuntimeBreakDeadline",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetRuntimeBreakTest::RunTest(const FString&)
{
	using namespace RTSNetDeliveryTestsPrivate;
	FRTSNetClientEvents Client;
	const auto Resolve = [](const FRTSNetEvent&)
	{
		return FRTSNetEventTarget{nullptr, true, false, true};
	};
	const auto Play = [](const FRTSNetEvent&, AActor*, float, bool)
	{
	};
	FRTSNetEventPlayout View{1., Resolve, Play};
	auto Wall = Probe(ERTSNetEventType::Break);
	Wall.Address.Kind = ERTSNetAddressKind::Runtime;
	Wall.Body[0] = uint8(ERTSNetFacet::Stage);
	Wall.Body[1] = 1;
	TestTrue(TEXT("runtime loading"), Deliver(Client, Wall, View) == ERTSNetEventRead::Ok);
	View.RenderSeconds = 15.;
	Client.Draw(View);
	TestEqual(TEXT("slow load keeps delta"), Client.Pending(), 1);
	View.RenderSeconds = 32.;
	Client.Draw(View);
	TestTrue(TEXT("failed runtime gives way to reliable facet"), Client.Pending() == 0 && Client.Unresolved == 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetFrameOrderTest, "RTS.Net.Events.FrameOrder",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetFrameOrderTest::RunTest(const FString&)
{
	using namespace RTSNetDeliveryTestsPrivate;
	FRTSNetClientEvents Client;
	bool bLoading = true;
	TArray<ERTSNetEventType> Played;
	const auto Resolve = [&](const FRTSNetEvent& Event)
	{
		const bool bWait = bLoading && Event.Type == ERTSNetEventType::Break;
		return FRTSNetEventTarget{nullptr, bWait, false, bWait};
	};
	const auto Play = [&](const FRTSNetEvent& Event, AActor*, float, bool bEndOnly)
	{
		if (Event.Type != ERTSNetEventType::ProbeA && not bEndOnly)
		{
			Played.Add(Event.Type);
		}
	};
	FRTSNetEventPlayout View{1., Resolve, Play};
	auto Wall = Probe(ERTSNetEventType::Break);
	Wall.Address.Kind = ERTSNetAddressKind::Map;
	Wall.Body[0] = uint8(ERTSNetFacet::Stage);
	Wall.Body[1] = 1;
	Deliver(Client, Wall, View);
	auto Fill = Probe(ERTSNetEventType::ProbeA);
	constexpr uint16 Limit = 64;
	for (uint16 Number = 1; Number <= Limit; ++Number)
	{
		Fill.Sequence = Number;
		Deliver(Client, Fill, View);
	}
	Client.Draw(View);
	Client.Draw(View);
	auto Death = Probe(ERTSNetEventType::Death, 1050);
	Death.Address = Wall.Address;
	Death.Size = 6;
	Death.Sequence = Limit + 1;
	Deliver(Client, Death, View);
	bLoading = false;
	View.RenderSeconds = 1.1;
	Client.Draw(View);
	TestTrue(TEXT("held Break retains its look after pressure clears"), Played.Num() == 2);
	TestTrue(TEXT("earlier Break before death"), Played.Num() == 2 && Played[0] == ERTSNetEventType::Break
		&& Played[1] == ERTSNetEventType::Death);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetMixedFullTest, "RTS.Net.Events.MixedFull",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetMixedFullTest::RunTest(const FString&)
{
	using namespace RTSNetDeliveryTestsPrivate;
	FRTSNetClientEvents Client;
	bool bBlocked = true;
	int32 Deaths = 0;
	const auto Resolve = [&](const FRTSNetEvent& Event)
	{
		return FRTSNetEventTarget{nullptr, bBlocked && Event.Type != ERTSNetEventType::Death, false};
	};
	const auto Play = [&](const FRTSNetEvent& Event, AActor*, float, bool)
	{
		Deaths += Event.Type == ERTSNetEventType::Death ? 1 : 0;
	};
	const FRTSNetEventPlayout View{1., Resolve, Play};
	auto Fill = Probe(ERTSNetEventType::ProbeA);
	for (int32 Index = 0; Index < Client.MaxHeld; ++Index)
	{
		Fill.Sequence = uint16(Index);
		Deliver(Client, Fill, View);
	}
	FRTSNetBatchHeader Header;
	Header.HostStampMs = Fill.StampMs;
	Header.EntryCount = 2;
	Header.EntryKind = uint8(Fill.BatchKind());
	uint8 Bytes[2 * FRTSNetEventWire::MaxEntryBytes + 1] = {};
	Fill.Sequence = uint16(Client.MaxHeld);
	auto Death = Probe(ERTSNetEventType::Death);
	Death.Sequence = Fill.Sequence + 1;
	int32 Size = 1 + FRTSNetEventWire::Write(Fill, Fill.StampMs, Bytes + 1);
	Size += FRTSNetEventWire::Write(Death, Fill.StampMs, Bytes + Size);
	const auto Payload = MakeArrayView(Bytes, Size);
	TestTrue(TEXT("ordinary refusal"), Client.Receive(Header, Payload, View, 0) == ERTSNetEventRead::Full);
	Client.Draw(View);
	TestEqual(TEXT("death admitted despite refusal"), Deaths, 1);
	bBlocked = false;
	Client.Draw(View);
	TestTrue(TEXT("retry accepted"), Client.Receive(Header, Payload, View, 0) == ERTSNetEventRead::Ok);
	Client.Draw(View);
	TestEqual(TEXT("no repeated death"), Deaths, 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetDeferredShellTest, "RTS.Net.Events.DeferredShell",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetDeferredShellTest::RunTest(const FString&)
{
	using namespace RTSNetDeliveryTestsPrivate;
	FRTSNetClientEvents Client;
	int32 ShellPlays = 0;
	const auto Resolve = [](const FRTSNetEvent&)
	{
		return FRTSNetEventTarget{};
	};
	const auto Play = [&](const FRTSNetEvent& Event, AActor*, float, bool bEndOnly)
	{
		if (Event.Type == ERTSNetEventType::ShellLaunch || Event.Type == ERTSNetEventType::ShellImpact)
		{
			TestFalse(TEXT("deferred shell keeps effects"), bEndOnly);
			++ShellPlays;
		}
	};
	FRTSNetEventPlayout View{1., Resolve, Play};
	constexpr uint16 FrameLimit = 64;
	auto Fill = Probe(ERTSNetEventType::ProbeA);
	for (uint16 Index = 0; Index < FrameLimit; ++Index)
	{
		Fill.Sequence = Index;
		Deliver(Client, Fill, View);
	}
	FRTSNetShellLaunch Launch;
	Launch.Owner.Id = 42;
	Launch.ShotId = 1;
	Launch.FlightMs = 1000;
	FRTSNetShellImpact Impact;
	Impact.ShotId = Launch.ShotId;
	Impact.Result = ERTSNetShellResult::Bounced;
	FRTSNetEvent Event;
	TestTrue(TEXT("encode launch"), FRTSNetEventWire::Launch(Launch, Event));
	Event.Sequence = FrameLimit;
	Event.StampMs = Fill.StampMs;
	TestTrue(TEXT("admit launch"), Deliver(Client, Event, View) == ERTSNetEventRead::Ok);
	TestTrue(TEXT("encode impact"), FRTSNetEventWire::Impact(Impact, Event));
	Event.Sequence = FrameLimit + 1;
	Event.StampMs = Fill.StampMs;
	TestTrue(TEXT("admit impact"), Deliver(Client, Event, View) == ERTSNetEventRead::Ok);
	Client.Draw(View);
	TestEqual(TEXT("bounded first draw"), ShellPlays, 0);
	View.RenderSeconds += .016;
	Client.Draw(View);
	TestEqual(TEXT("both on next draw"), ShellPlays, 2);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetBurstRefusalTest, "RTS.Net.Events.BurstRetryAfterFull",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetBurstRefusalTest::RunTest(const FString&)
{
	using namespace RTSNetDeliveryTestsPrivate;
	FRTSNetClientEvents Client;
	bool bWait = true;
	int32 Played = 0;
	const auto Resolve = [&](const FRTSNetEvent&) { return FRTSNetEventTarget{nullptr, bWait, false}; };
	const auto Play = [&](const FRTSNetEvent& Event, AActor*, float, bool)
	{
		Played += Event.Type == ERTSNetEventType::TraceBurst ? 1 : 0;
	};
	const FRTSNetEventPlayout View{1., Resolve, Play};
	auto Fill = Probe(ERTSNetEventType::ProbeA);
	for (int32 Index = 0; Index < Client.MaxHeld; ++Index)
	{
		Fill.Sequence = uint16(Index);
		Deliver(Client, Fill, View);
	}
	auto Burst = Probe(ERTSNetEventType::TraceBurst);
	Burst.Body[1] = 1;
	Burst.Size = 6;
	TestTrue(TEXT("full refuses original"), Deliver(Client, Burst, View) == ERTSNetEventRead::Full);
	bWait = false;
	Client.Draw(View);
	Deliver(Client, Burst, View);
	Deliver(Client, Burst, View);
	for (int32 Frame = 0; Frame < 5; ++Frame)
	{
		Client.Draw(View);
	}
	TestEqual(TEXT("retry once"), Played, 1);
	return true;
}
#endif
