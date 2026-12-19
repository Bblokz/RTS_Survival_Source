#include "RTSOwnerSession.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

namespace RTSOwnerTest
{
	constexpr auto Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr auto Golden = TEXT("54730A3E8B23A48FB9A5FB39E4BDB83513CC7BD654272439B46AC5099F912EFB");
	const FOwnerKey Metal{EOwnerField::Resource, 0, 7};
	const FOwnerKey Job{EOwnerField::Job, 999, 13};

	FOwnerFrame Initial()
	{
		FOwnerFrame Frame;
		Frame.Stamp = 42;
		Frame.Values.Add(Metal, FOwnerValue{123, 500});
		return Frame;
	}

	bool Transfer(FRTSOwnerPublisher& Host, FRTSOwnerMirror& Guest, const bool bGap = false)
	{
		FOwnerPacket Packet;
		TOptional<FOwnerPacket> Reply;
		while (Host.Next(Packet))
		{
			if (bGap && Packet.Kind == RTSOwnerWire::Delta)
			{
				constexpr int32 BaseOffset = 5;
				Packet.Body.Data[BaseOffset] ^= 1;
			}
			if (not Guest.Receive(Packet.Kind, Packet.Body, Reply))
			{
				return false;
			}
		}
		return Reply.IsSet() && Host.Reply(Reply->Kind, Reply->Body);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSOwnerRoleTest, "RTS.Net.Owner.Roles", RTSOwnerTest::Flags)
bool FRTSOwnerRoleTest::RunTest(const FString& Parameters)
{
	for (uint8 Owner = 0; Owner <= 3; ++Owner)
	{
		for (uint8 Viewer = 0; Viewer <= 3; ++Viewer)
		{
			for (const bool bLocal : {false, true})
			{
				FRTSControllerBinding Binding;
				const bool bValid = bLocal ? (Owner == Viewer && (Owner == 1 || Owner == 2))
					: (Owner == 2 && Viewer == 1);
				TestEqual(TEXT("seat"), Binding.Bind(Owner, Viewer, bLocal), bValid);
				TestFalse(TEXT("audio before attachment"), Binding.StartAudio());
				TestFalse(TEXT("release before attachment"), Binding.ApplyBaseline(true));
				if (bValid)
				{
					// Attach sets this only after checking the start, loadout and controller.
					Binding.Phase = bLocal ? EOwnerPhase::LocalReady : EOwnerPhase::RemoteReady;
				}
				TestEqual(TEXT("pool"), Binding.StartAudio(), bValid && bLocal);
				TestFalse(TEXT("duplicate"), Binding.StartAudio());
				TestFalse(TEXT("early"), Binding.ApplyBaseline(false));
				TestEqual(TEXT("released"), Binding.ApplyBaseline(true), bValid);
				Binding.Detach();
				TestFalse(TEXT("stale"), Binding.ApplyBaseline(true));
				TestFalse(TEXT("reuse"), Binding.Bind(Owner, Viewer, bLocal));
			}
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSOwnerWireTest, "RTS.Net.Owner.Atomic", RTSOwnerTest::Flags)
bool FRTSOwnerWireTest::RunTest(const FString& Parameters)
{
	using namespace RTSOwnerTest;
	FRTSOwnerPublisher Host;
	FRTSOwnerMirror Guest;
	FOwnerFrame Current = Initial();
	TestTrue(TEXT("init"), Host.Publish(Current) && Transfer(Host, Guest));
	TestEqual(TEXT("golden"), Guest.Frame().Digest(), FString(Golden));
	TestTrue(TEXT("full install"), Guest.Changes() == nullptr);
	Current.Values.FindChecked(Metal).Amount += 1;
	TestFalse(TEXT("coalesced"), Host.Publish(Current));
	Current.Values.FindChecked(Metal).Amount -= 100;
	Current.Values.Add(Job, FOwnerValue{1});
	TestTrue(TEXT("spend"), Host.Publish(Current) && Transfer(Host, Guest));
	TestEqual(TEXT("exact"), Guest.Frame().Values.FindChecked(Metal).Amount, 24);
	Current.Values.Remove(Job);
	TestTrue(TEXT("tombstone"), Host.Publish(Current) && Transfer(Host, Guest));
	TestFalse(TEXT("late spawn"), Guest.Frame().Values.Contains(Job));
	TestTrue(TEXT("tombstone invalidates trainer"), Guest.Changes() && Guest.Changes()->Contains(Job));
	Current.Values.FindChecked(Metal).Amount -= 1;
	TestTrue(TEXT("gap"), Host.Publish(Current) && Transfer(Host, Guest, true));
	TestFalse(TEXT("blocked"), Guest.Ready());
	TestEqual(TEXT("atomic"), Guest.Frame().Values.FindChecked(Metal).Amount, 24);
	TestTrue(TEXT("repair"), Host.Publish(Current) && Transfer(Host, Guest));
	TestEqual(TEXT("once"), Host.Repairs(), 1u);
	TestTrue(TEXT("equal"), Guest.Frame().Digest() == Host.Confirmed().Digest());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSOwnerDirtyTest, "RTS.Net.Owner.DirtyCapture", RTSOwnerTest::Flags)
bool FRTSOwnerDirtyTest::RunTest(const FString&)
{
	using namespace RTSOwnerTest;
	FRTSOwnerPublisher Host;
	FRTSOwnerMirror Guest;
	FOwnerFrame Current = Initial();
	TSet<FOwnerKey> Dirty;
	TestTrue(TEXT("baseline ignores journal"), Host.Publish(Current, false, &Dirty) && Transfer(Host, Guest));
	TestFalse(TEXT("idle"), Host.Publish(Current, false, &Dirty));
	Dirty.Add(Job);
	Dirty.Add(Metal);
	Current.Values.Add(Job, FOwnerValue{1});
	Current.Values.FindChecked(Metal).Amount -= 10;
	TestTrue(TEXT("insert and debit"), Host.Publish(Current, false, &Dirty) && Transfer(Host, Guest));
	TestEqual(TEXT("independent full digest"), Guest.Frame().Digest(), Host.Confirmed().Digest());
	Current.Values.Remove(Job);
	Dirty.Remove(Metal);
	TestTrue(TEXT("remove"), Host.Publish(Current, false, &Dirty) && Transfer(Host, Guest));
	TestFalse(TEXT("job gone"), Guest.Frame().Values.Contains(Job));
	Dirty.Reset();
	TestTrue(TEXT("forced fence"), Host.Publish(Current, true, &Dirty) && Transfer(Host, Guest));
	TestEqual(TEXT("no repair"), Host.Repairs(), 0u);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSOwnerHostileTest, "RTS.Net.Owner.Hostile", RTSOwnerTest::Flags)
bool FRTSOwnerHostileTest::RunTest(const FString& Parameters)
{
	using namespace RTSOwnerTest;
	FRTSOwnerPublisher Host;
	FRTSOwnerMirror Guest;
	auto Frame = Initial();
	TestTrue(TEXT("init"), Host.Publish(Frame));
	FOwnerPacket Header;
	if (not Host.Next(Header) || not Header.Body.Data.IsValidIndex(4))
	{
		return false;
	}
	Header.Body.Data[4] = FRTSMatchSlots::Host;
	TOptional<FOwnerPacket> Reply;
	TestFalse(TEXT("p1"), Guest.Receive(Header.Kind, Header.Body, Reply));
	Host = FRTSOwnerPublisher();
	Guest = FRTSOwnerMirror();
	TestTrue(TEXT("restore"), Host.Publish(Frame) && Transfer(Host, Guest));
	Frame.Values.Add(Job, FOwnerValue{1});
	TestTrue(TEXT("change"), Host.Publish(Frame));
	FRTSStartWire Need;
	Need.Put(1);
	TestFalse(TEXT("early repair"), Host.Reply(RTSOwnerWire::Need, Need));
	Need.Cursor = 0;
	FOwnerPacket Packet;
	while (Host.Next(Packet))
	{
		if (not Guest.Receive(Packet.Kind, Packet.Body, Reply))
		{
			return false;
		}
	}
	if (not Reply.IsSet())
	{
		return false;
	}
	for (const auto Kind : {RTSOwnerWire::Applied, RTSOwnerWire::Need})
	{
		const auto Good = Kind == RTSOwnerWire::Need ? Need : Reply->Body;
		for (int32 Byte = 0; Byte < Good.Data.Num(); ++Byte)
		{
			auto Bad = Good;
			Bad.Data[Byte] ^= 1;
			TestFalse(TEXT("mutation"), Host.Reply(Kind, Bad));
			Bad.Data.SetNum(Byte);
			TestFalse(TEXT("truncated"), Host.Reply(Kind, Bad));
		}
		auto Extra = Good;
		Extra.Data.Add(0);
		TestFalse(TEXT("trailing"), Host.Reply(Kind, Extra));
		TestFalse(TEXT("wrong direction"), Host.Reply(RTSOwnerWire::Rows, Extra));
	}
	TestTrue(TEXT("valid"), Host.Reply(Reply->Kind, Reply->Body));
	TestFalse(TEXT("replay"), Host.Reply(RTSOwnerWire::Need, Need));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSOwnerClockTest, "RTS.Net.Owner.Display", RTSOwnerTest::Flags)
bool FRTSOwnerClockTest::RunTest(const FString& Parameters)
{
	FOwnerTimer Timer{100, 1000, 250, 500, false, 1, 1600};
	TestTrue(TEXT("valid"), Timer.Valid());
	TestEqual(TEXT("rate"), Timer.Display(300), 350u);
	TestEqual(TEXT("clamp"), Timer.Display(MAX_uint64), 1000u);
	Timer.bHeld = true;
	Timer.End = 0;
	TestTrue(TEXT("hold"), Timer.Valid() && Timer.Display(MAX_uint64) == 250);
	FRTSOwnerMirror Mirror;
	FOwnerNotice Notice{1, 2, 3, -1, 5, 6, 7};
	auto Packet = Notice.Encode();
	TestTrue(TEXT("decode"), Notice.Decode(Packet.Body));
	TestTrue(TEXT("first"), Mirror.AcceptNotice(Notice, 6));
	TestFalse(TEXT("repeat"), Mirror.AcceptNotice(Notice, 6));
	Notice.Id++;
	TestFalse(TEXT("expired"), Mirror.AcceptNotice(Notice, 7));
	FRTSOwnerView View;
	View.Receipt(1, 2);
	TestTrue(TEXT("early receipt"), View.Pending.Contains(1));
	View.Frame.Revision = 2;
	View.Receipt(1, 2);
	View.Receipt(2, 2);
	TestTrue(TEXT("late receipt"), View.Pending.IsEmpty());
	return true;
}
#endif
