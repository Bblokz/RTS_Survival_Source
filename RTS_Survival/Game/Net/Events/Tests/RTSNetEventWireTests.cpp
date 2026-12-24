// Copyright (C) Bas Blokzijl - All rights reserved.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "RTS_Survival/Game/Net/Events/RTSNetClientEvents.h"
#include "RTS_Survival/Game/Net/Events/RTSNetEventWire.h"

namespace RTSNetEventWireTestsPrivate
{
	// events_model.py, with a different batch generation from the generation of the death.
	void Check(FAutomationTestBase& Test, const uint8 Kind, const TCHAR* Hex)
	{
		FRTSNetBatchHeader Header;
		Header.HostStampMs = 2000;
		Header.EntryCount = 1;
		Header.EntryKind = Kind;
		const int32 Prefix = FRTSNetEventWire::HasGeneration(ERTSNetBatchEntryKind(Kind)) ? 1 : 0;
		TArray<uint8> Bytes;
		Bytes.SetNum(FCString::Strlen(Hex) / 2 + Prefix);
		Bytes[0] = 9;
		HexToBytes(FString(Hex), Bytes.GetData() + Prefix);
		TArray<FRTSNetEvent> Out;
		for (int32 Cut = 0; Cut < Bytes.Num(); ++Cut)
		{
			Test.TestTrue(TEXT("cut refused"), FRTSNetEventWire::Read(Header, MakeArrayView(Bytes.GetData(), Cut), Out)
				!= ERTSNetEventRead::Ok);
		}
		if (not Test.TestTrue(Hex, FRTSNetEventWire::Read(Header, Bytes, Out) == ERTSNetEventRead::Ok && Out.Num() == 1))
		{
			return;
		}
		const FRTSNetEvent& Event = Out[0];
		uint8 Buffer[FRTSNetEventWire::MaxEntryBytes];
		const int32 Written = FRTSNetEventWire::Write(Event, Header.HostStampMs, Buffer);
		Test.TestEqual(TEXT("same entry"), BytesToHex(Buffer, Written), FString(Hex));
		if (Event.Type == ERTSNetEventType::Look)
		{
			Test.TestEqual(TEXT("Look carries sending roster"), int32(Event.Generation), 9);
		}
		if (Event.Type == ERTSNetEventType::Death)
		{
			FRTSNetClientEvents Client;
			const auto Resolve = [](const FRTSNetEvent&)
			{
				return FRTSNetEventTarget{};
			};
			const auto Play = [](const FRTSNetEvent&, AActor*, float, bool)
			{
			};
			FRTSNetEventPlayout View{1.0, Resolve, Play};
			Test.TestTrue(TEXT("admit death before hand timer"), Client.Receive(Header, Bytes, View, 9) == ERTSNetEventRead::Ok);
			Test.TestTrue(TEXT("death at release cancels"), Client.HasScheduledDeath(Event.Address.Key(), 1000, 1400));
			Test.TestFalse(TEXT("later death cannot cancel"), Client.HasScheduledDeath(Event.Address.Key(), 1000, 1399));
			Test.TestFalse(TEXT("slot reuse"), Client.HasScheduledDeath(Event.Address.Key(), 1500, 2000));
			Test.TestTrue(TEXT("hook generation and stamp"), Event.Generation == 7 && Event.StampMs == 1400
				&& Event.Address.Id == 98 && Event.Address.Kind == ERTSNetAddressKind::Soldier);
		}
		Bytes.Add(0);
		Test.TestTrue(TEXT("trailing data refused"), FRTSNetEventWire::Read(Header, Bytes, Out) != ERTSNetEventRead::Ok);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetEventKnownBytesTest, "RTS.Net.Events.KnownBytes",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetEventKnownBytesTest::RunTest(const FString& Parameters)
{
	using namespace RTSNetEventWireTestsPrivate;
	TestEqual(TEXT("protocol"), int32(FRTSNetWireSetup::CurrentProtocolVersion), 28);
	Check(*this, 3, TEXT("01FE8903890201051478563412")); // swapped
	Check(*this, 3, TEXT("0100890307000008008000200100000000")); // hidden
	Check(*this, 3, TEXT("01FE890309051478563412")); // burst
	Check(*this, 3, TEXT("01FE8903490000000000")); // cancel
	Check(*this, 3, TEXT("023412000C00A80103010000080080002000400000E8030A00F401")); // launch
	Check(*this, 3, TEXT("033412000C0001000008008000208080C01200000000")); // impact
	Check(*this, 3, TEXT("84341207FF58028903020A0B0C")); // death
	Check(*this, 3, TEXT("05341200870101040000010203040506")); // break
	Check(*this, 3, TEXT("063412000000010000080080002000000800800020")); // drop
	Check(*this, 3, TEXT("063412FFFE0112020100000800800020")); // one
	Check(*this, 3, TEXT("073412000701020300000800800020000008008000205A")); // cast
	Check(*this, 3, TEXT("08341200000102")); // notice
	Check(*this, 3, TEXT("89341207008903000000000000000000000000")); // throw
	Check(*this, 3, TEXT("0A341200000000000000000000")); // explode
	Check(*this, 3, TEXT("0B00A801000000000000000000000000")); // strafe
	Check(*this, 3, TEXT("0C0089032A")); // knockdown
	Check(*this, 3, TEXT("1400890301020304050607080000000000000000")); // behaviour feedback
	Check(*this, 3, TEXT("15341200A801050709FEFFFFFF0000080080002000000800800020")); // cue
	Check(*this, 3, TEXT("15341200000C020000000800800020")); // worldcue
	Check(*this, 3, TEXT("160089030E0003")); // softcue
	Check(*this, 3, TEXT("0D34120012A801030201")); // escape
	Check(*this, 4, TEXT("89038C2D328009")); // soldier
	Check(*this, 5, TEXT("A801891208")); // mount
	Check(*this, 6, TEXT("A801012C01")); // look
	Check(*this, 6, TEXT("890302A000")); // soldiermax
	Check(*this, 6, TEXT("A8018008020405")); // fittings
	Check(*this, 6, TEXT("A801801001")); // turret
	Check(*this, 6, TEXT("A801802001FF")); // racks
	Check(*this, 6, TEXT("A80180400305")); // magazine
	Check(*this, 6, TEXT("A8018080020180")); // extras
	Check(*this, 6, TEXT("870180020402640800")); // timer
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetEventShellsTest, "RTS.Net.Events.Shells",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetEventShellsTest::RunTest(const FString& Parameters)
{
	FRTSNetShellLaunch Launch;
	Launch.Owner.Id = 42;
	Launch.Direction = FRotator(14.1, 150.25, 0);
	Launch.Position = FVector(333.3, -300.2, 220.1);
	Launch.Speed = 12001;
	Launch.Target.Id = 99;
	Launch.FlightMs = 2000;
	FRTSNetEvent Event;
	for (uint8 Kind = 0; Kind <= uint8(ERTSNetShellKind::ICBM); ++Kind)
	{
		Launch.Kind = ERTSNetShellKind(Kind);
		FRTSNetShellLaunch Result;
		TestTrue(TEXT("encode"), FRTSNetEventWire::Launch(Launch, Event));
		TestTrue(TEXT("decode"), FRTSNetEventWire::ReadLaunch(Event, Result));
		TestTrue(TEXT("grid"), Result.Position.Equals(Launch.Position, 2));
		TestTrue(TEXT("velocity"), Result.Direction.Equals(Launch.Direction, .006)
			&& FMath::Abs(Result.Speed - Launch.Speed) <= 1);
		TestTrue(TEXT("kind and expiry"), Result.Kind == Launch.Kind
			&& Event.LifetimeMs() == (Kind == uint8(ERTSNetShellKind::ICBM) ? 0u : 2000u));
	}
	FRTSNetShellImpact Impact;
	Impact.Normal = FVector(1, 2, -3).GetSafeNormal();
	Impact.Target.Id = 5;
	for (uint8 Result = 0; Result <= uint8(ERTSNetShellResult::Faded); ++Result)
	{
		Impact.Result = ERTSNetShellResult(Result);
		FRTSNetShellImpact Copy;
		TestTrue(TEXT("impact"), FRTSNetEventWire::Impact(Impact, Event) && FRTSNetEventWire::ReadImpact(Event, Copy)
			&& Impact.Result == Copy.Result && Copy.Target.Id == 5 && Copy.Normal.Equals(Impact.Normal, 0.03));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetSoldierStampTest, "RTS.Net.Events.SoldierStamp",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetSoldierStampTest::RunTest(const FString& Parameters)
{
	FRTSNetClientEvents Client;
	FRTSNetBatchHeader Header;
	Header.EntryKind = uint8(ERTSNetBatchEntryKind::SoldierState);
	Header.EntryCount = 1;
	Header.HostStampMs = 1000;
	const TArray<uint8> Bytes = {9, 0x89, 0x03, 0};
	FRTSNetEvent Fall;
	Fall.Type = ERTSNetEventType::Knockdown;
	Fall.StampMs = Header.HostStampMs - 1;
	const auto Resolve = [&Fall](const FRTSNetEvent& State)
	{
		Fall.Address = State.Address;
		return FRTSNetEventTarget{};
	};
	const auto Play = [](const FRTSNetEvent&, AActor*, float, bool)
	{
	};
	FRTSNetEventPlayout View{0.9, Resolve, Play};
	TestTrue(TEXT("regular admitted"), Client.Receive(Header, Bytes, View, 9) == ERTSNetEventRead::Ok);
	TestFalse(TEXT("queued state is not applied"), Client.HasNewerSoldierState(Fall));
	View.RenderSeconds = 1.1;
	Client.Draw(View);
	TestTrue(TEXT("older fall cannot set prone"), Client.HasNewerSoldierState(Fall));
	Fall.StampMs = Header.HostStampMs;
	TestFalse(TEXT("equal stamp retains collection order"), Client.HasNewerSoldierState(Fall));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetEventMalformedTest, "RTS.Net.Events.Malformed",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetEventMalformedTest::RunTest(const FString& Parameters)
{
	FRTSNetBatchHeader Header;
	Header.EntryKind = 3;
	Header.EntryCount = 1;
	Header.HostStampMs = 1000;
	TArray<FRTSNetEvent> Out;
	TArray<uint8> Bytes = {9, 127};
	TestTrue(TEXT("unknown"), FRTSNetEventWire::Read(Header, Bytes, Out) == ERTSNetEventRead::UnknownType);
	Bytes = {9, 132, 0, 0, 0, 0, 8, 0, 0, 0, 0};
	TestTrue(TEXT("soldier flag with pawn"), FRTSNetEventWire::Read(Header, Bytes, Out) == ERTSNetEventRead::Malformed);
	Header.EntryKind = 6;
	// Protocol 12 prefixes the entire Look batch with the sending roster generation.
	Bytes = {9, 8, 129, 2, 0, 0, 1, 2, 3, 4, 5};
	TestTrue(TEXT("split fields"), FRTSNetEventWire::Read(Header, Bytes, Out) == ERTSNetEventRead::Ok
		&& Out.Num() == 2 && Out[0].SubKey() == 0 && Out[1].SubKey() == 8
		&& Out[0].Generation == 9 && Out[1].Generation == 9 && Out[0].Address.Key() == 8 && Out[1].Address.Key() == 8
		&& Out[0].Size == 3 && Out[1].Size == 7 && Out[1].Body[2] == 1 && Out[1].Body[6] == 5);
	for (int32 Cut = 0; Cut < Bytes.Num(); ++Cut)
	{
		TestTrue(TEXT("truncated split Look refused"), FRTSNetEventWire::Read(Header,
			MakeArrayView(Bytes.GetData(), Cut), Out) == ERTSNetEventRead::Malformed);
	}
	Bytes.RemoveAt(0);
	TestTrue(TEXT("old split fixture refused"), FRTSNetEventWire::Read(Header, Bytes, Out) == ERTSNetEventRead::Malformed);
	FRandomStream Random(17);
	for (int32 Trial = 0; Trial < 10000; ++Trial)
	{
		Header.EntryKind = uint8(Random.RandRange(3, 6));
		Bytes.SetNum(Random.RandRange(0, 64));
		for (uint8& Byte : Bytes)
		{
			Byte = uint8(Random.GetUnsignedInt());
		}
		const auto Result = FRTSNetEventWire::Read(Header, Bytes, Out);
		TestTrue(TEXT("bounded"), Result != ERTSNetEventRead::Ok || (Out.Num() >= 1 && Out.Num() <= int32(ERTSNetLookField::Count)));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetEventBatchFaultTest, "RTS.Net.Events.BatchFaults",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetEventBatchFaultTest::RunTest(const FString&)
{
	FRTSNetBatchHeader Header;
	Header.EntryKind = 3;
	Header.EntryCount = 1;
	Header.HostStampMs = 70000;
	TArray<FRTSNetEvent> Out;
	TArray<uint8> Bytes = {9, 4, 1, 0, 255, 255, 255, 8, 0, 0, 0, 0};
	const auto Read = [&]() { return FRTSNetEventWire::Read(Header, Bytes, Out); };
	TestTrue(TEXT("saturated age"), Read() == ERTSNetEventRead::Ok && Out.Num() == 1
		&& Out[0].bSaturatedAge && Out[0].StampMs == 4465);
	Header.HostStampMs = 2000;
	TestTrue(TEXT("elapsed exceeds stamp"), Read() == ERTSNetEventRead::Malformed);
	Bytes.SetNum(5);
	TestTrue(TEXT("short age escape"), Read() == ERTSNetEventRead::Malformed);
	Bytes = {9, 2, 1, 0, 0, 12, 0, 8};
	TestTrue(TEXT("short tail after shot splice"), Read() == ERTSNetEventRead::Malformed);
	const TArray<uint8> Valid = {4, 1, 0, 0, 8, 0, 0, 0, 0};
	Bytes = {9};
	for (int32 Index = 0; Index < 25; ++Index)
	{
		Bytes.Append(Valid);
	}
	Header.EntryCount = 25;
	TestTrue(TEXT("assured limit"), Read() == ERTSNetEventRead::Malformed);
	Bytes.SetNum(1 + 24 * Valid.Num());
	Header.EntryCount = 24;
	TestTrue(TEXT("valid prefix"), Read() == ERTSNetEventRead::Ok);
	FRandomStream Random(113);
	for (int32 Trial = 0; Trial < 256; ++Trial)
	{
		const int32 Offset = 1 + Random.RandRange(0, 23) * Valid.Num();
		Bytes[Offset] = 127;
		TestTrue(TEXT("bad kth tag rejects batch"), Read() != ERTSNetEventRead::Ok);
		Bytes[Offset] = Valid[0];
	}
	return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetHeldThrowTest, "RTS.Net.Events.DeathCancelsHeldThrow",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetHeldThrowTest::RunTest(const FString&)
{
	FRTSNetClientEvents Client;
	constexpr uint64 Soldier = 769;
	int32 Cancelled = 0;
	auto Hand = MakeShared<FRTSNetClientEvents::FHand>();
	Hand->Shot = 655;
	Hand->Stamp = 86014;
	Hand->Cancel = [&Cancelled]()
	{
		++Cancelled;
	};
	Client.Hands.Add(Soldier, Hand);
	Client.CancelHand(Soldier, 45552);
	TestEqual(TEXT("previous occupant unaffected"), Cancelled, 0);
	Client.CancelHand(Soldier + 1, 86910);
	TestEqual(TEXT("other soldier unaffected"), Cancelled, 0);
	Client.CancelHand(Soldier, 86910);
	Client.CancelHand(Soldier, 86910);
	TestEqual(TEXT("pool teardown cannot lose or duplicate cancellation"), Cancelled, 1);
	Hand->Shot = 0;
	Client.Hands.Add(Soldier, Hand);
	Client.CancelHand(Soldier, 86910);
	TestEqual(TEXT("released projectile survives"), Cancelled, 1);
	return true;
}

#endif
