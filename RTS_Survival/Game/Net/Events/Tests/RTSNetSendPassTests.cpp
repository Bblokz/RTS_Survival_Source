// Copyright (C) Bas Blokzijl - All rights reserved.

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "RTS_Survival/Game/Net/Events/RTSNetStateSender.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetReadyPassTest, "RTS.Net.Events.ReadyPass",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetReadyPassTest::RunTest(const FString&)
{
	FRTSNetEventSender Sender;
	FRTSNetEventFrame Frame;
	Frame.Copies = 1;
	Frame.ResendMs = 100;
	FRTSNetMoveBatchWriter Writer;
	const auto Stage = [&](const uint32 Stamp, const ERTSNetPriority Priority)
	{
		Frame.StampMs = Stamp;
		Frame.Frame = Stamp;
		Sender.BeginFrame(Frame);
		Writer.Begin(1, Stamp, 1, ERTSNetBatchEntryKind::Events);
		Writer.TryAppendRosterGeneration(0);
		return Sender.HasDue(Priority) && Sender.Stage(Priority, Writer);
	};
	FRTSNetEvent Event;
	Event.Type = ERTSNetEventType::ProbeA;
	Event.Address.Id = 42;
	Event.Size = 4;
	Event.StampMs = 1000;
	TestTrue(TEXT("assured added"), Sender.Add(Event));
	TestTrue(TEXT("first offer"), Stage(1000, ERTSNetPriority::Assured));
	TestTrue(TEXT("refusal preserves due work"), Sender.HasDue(ERTSNetPriority::Assured));
	Sender.Commit(1);
	TestFalse(TEXT("no second batch"), Sender.HasDue(ERTSNetPriority::Assured));
	TestFalse(TEXT("wait for retry"), Stage(1010, ERTSNetPriority::Assured));
	TestFalse(TEXT("still sleeping"), Stage(1020, ERTSNetPriority::Assured));
	Event.Type = ERTSNetEventType::ProbeU;
	TestTrue(TEXT("new burst wakes sleeping sender"), Sender.Add(Event) && Stage(1030, ERTSNetPriority::Burst));
	Sender.Commit(2);
	TestFalse(TEXT("no early resend"), Stage(1040, ERTSNetPriority::Assured));
	Frame.ResendMs = 60;
	TestTrue(TEXT("RTT change wakes earlier retry"), Stage(1060, ERTSNetPriority::Assured));
	Sender.Commit(3);
	TestFalse(TEXT("retry waiting"), Stage(1070, ERTSNetPriority::Assured));
	FRTSNetAckedBatches Ack;
	Ack.Num = 1;
	Ack.BatchNumbers[0] = 1;
	Sender.NoteBatchesAcked(Ack);
	TestFalse(TEXT("older copy confirms"), Stage(1080, ERTSNetPriority::Assured));
	TestEqual(TEXT("ACK wakes compaction"), Sender.Waiting(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetStateCursorTest, "RTS.Net.Events.StateCursor",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetStateCursorTest::RunTest(const FString&)
{
	FRTSNetStateSender Sender;
	FRTSNetEventFrame Frame;
	Frame.StampMs = 1000;
	FRTSNetEventStats Stats;
	FRTSNetMoveBatchWriter Writer;
	FRTSNetEvent Event;
	Event.Type = ERTSNetEventType::Look;
	Event.Body[0] = 1;
	Event.Size = 3;
	constexpr int32 Rows = 300;
	TSet<uint32> Buckets;
	for (int32 Index = 0; Index < Rows; ++Index)
	{
		const FRTSNetSquadSlotId Slot{uint32(Index / 5 + 1), uint8(Index % 5)};
		Event.Address = {Slot.ToUnitId().Value, ERTSNetAddressKind::Soldier};
		Buckets.Add(GetTypeHash(FRTSNetSourceKey{Event.Address.Key()}) % 256);
		TestTrue(TEXT("valid soldier health"), Sender.Set(Event));
	}
	TestTrue(TEXT("squad bits contribute to bucket"), Buckets.Num() > 128);
	Sender.Prepare(Frame);
	constexpr auto Kind = ERTSNetBatchEntryKind::Look;
	const auto Offer = [&]()
	{
		Writer.Begin(1, Frame.StampMs, 1, Kind);
		Writer.TryAppendRosterGeneration(0);
		return Sender.Stage(Kind, Writer) ? int32(Writer.GetNumEntries()) : 0;
	};
	const int32 First = Offer();
	TestTrue(TEXT("fixture spans batches"), First > 0 && First < Rows);
	TestEqual(TEXT("refused rows offered again"), Offer(), First);
	int32 Accepted = 0;
	for (int32 Number = 1; Number <= Rows && Sender.HasDue(Kind); ++Number)
	{
		const int32 Count = Offer();
		if (not TestTrue(TEXT("pending rows advance"), Count > 0))
		{
			return false;
		}
		Accepted += Count;
		Sender.Commit(uint16(Number), Stats);
	}
	TestEqual(TEXT("each row sent once"), Accepted, Rows);
	TestEqual(TEXT("no ACK yet"), Sender.Waiting(), Rows);
	Frame.StampMs += 100;
	Sender.Prepare(Frame);
	TestEqual(TEXT("lost rows reappear"), Offer(), First);
	return true;
}

#endif
