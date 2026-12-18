// Copyright (C) Bas Blokzijl - All rights reserved.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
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
		if (Event.Type == ERTSNetEventType::Death)
		{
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
	TestEqual(TEXT("protocol"), int32(FRTSNetWireSetup::CurrentProtocolVersion), 8);
	Check(*this, 3, TEXT("01FE890309051478563412")); // burst
	Check(*this, 3, TEXT("023412000C00A80103010000080080002000400000E8030A00F401")); // launch
	Check(*this, 3, TEXT("033412000C0001000008008000208080C01200000000")); // impact
	Check(*this, 3, TEXT("84341207FF58028903020A0B0C")); // death
	Check(*this, 3, TEXT("05341200870101040000010203040506")); // break
	Check(*this, 3, TEXT("063412FFFE0112020100000800800020")); // one
	Check(*this, 3, TEXT("073412000701020300000800800020000008008000205A")); // cast
	Check(*this, 3, TEXT("08341200000102")); // notice
	Check(*this, 3, TEXT("89341207008903000000000000000000000000")); // throw
	Check(*this, 3, TEXT("0A341200000000000000000000")); // explode
	Check(*this, 3, TEXT("0B00A801000000000000000000000000")); // strafe
	Check(*this, 3, TEXT("0C0089032A")); // knockdown
	Check(*this, 3, TEXT("0D34120012A801030201")); // escape
	Check(*this, 4, TEXT("89038C2D328009")); // soldier
	Check(*this, 5, TEXT("A801891208")); // mount
	Check(*this, 6, TEXT("A801012C01")); // look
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
	Bytes = {8, 129, 2, 0, 0, 1, 2, 3, 4, 5};
	TestTrue(TEXT("split fields"), FRTSNetEventWire::Read(Header, Bytes, Out) == ERTSNetEventRead::Ok
		&& Out.Num() == 2 && Out[0].SubKey() == 0 && Out[1].SubKey() == 8);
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
		TestTrue(TEXT("bounded"), Result != ERTSNetEventRead::Ok || (Out.Num() >= 1 && Out.Num() <= 9));
	}
	return true;
}
#endif
