#include "RTSGarrison.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "../Orders/RTSOrderCodec.h"
#include "../State/RTSNetWorldRecords.h"
#include "../Events/RTSNetEventTypes.h"
#include "../Resume/RTSResumeSession.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSApartmentWireTest, "RTS.Net.Orders.Apartment",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSApartmentWireTest::RunTest(const FString&)
{
	constexpr uint32 Apartment = 0x12345678;
	const TArray<uint8> Occupied = {0x78, 0x56, 0x34, 0x12, 3, 0};
	const TArray<uint8> Empty = {0, 0, 0, 0, 0, 0};
	TestTrue(TEXT("Apartment and one-based window"), FRTSGarrison::Encode(Apartment, 3) == Occupied);
	TestTrue(TEXT("Departure clears both fields"), FRTSGarrison::Encode(0, 0) == Empty);
	for (const auto Type : {ERTSPlayerCommandType::MoveUnits, ERTSPlayerCommandType::MoveSquadsPlanned})
	{
		FRTSOrderIntent Intent;
		Intent.Type = Type;
		Intent.Flags = RTSPlayerCommandFlags::ResetQueue;
		Intent.Subtype = FRTSGarrison::WindowMove;
		Intent.Revision = Apartment;
		auto& Source = Intent.Sources.AddDefaulted_GetRef();
		Source.Address = {2, ERTSNetAddressKind::Pawn};
		Source.Incarnation = Source.Capability = Source.Ownership = 1;
		TArray<uint8> Bytes;
		FRTSOrderIntent Decoded;
		TestTrue(TEXT("Apartment order"), FRTSOrderCodec::Encode(Intent, Bytes)
			&& FRTSOrderCodec::Decode(Bytes, Decoded) && Decoded.Revision == Apartment && Decoded.Type == Type);
		Intent.Point.X = 100;
		TestFalse(TEXT("No client destination"), FRTSOrderCodec::Encode(Intent, Bytes));
		Intent.Point.X = 0;
		Intent.Revision = 0;
		TestFalse(TEXT("Missing apartment"), FRTSOrderCodec::Encode(Intent, Bytes));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSWindowWorldRecordTest, "RTS.Net.Orders.ApartmentWorldRecords",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSWindowWorldRecordTest::RunTest(const FString&)
{
	FRTSNetHostWorldRecords Host;
	FRTSNetWorldRecord Record;
	// Squad 6, slot 1 in the ToCopySmall fixture.
	Record.Address = 773;
	Record.Generation = 1;
	Record.Facet = uint8(ERTSNetFacet::Garrison);
	Record.Version = 1;
	Record.Body = FRTSGarrison::Encode(24, 8);
	Host.AddObjectState(Record);
	++Record.Version;
	Record.Body = FRTSGarrison::Encode(0, 0);
	Host.AddObjectState(Record);
	TArray<uint8> Packet;
	TArray<FRTSNetWorldRecord> Received;
	if (not TestTrue(TEXT("Both updates survive the world decoder"), Host.BuildMessage(Packet)
		&& FRTSNetWorldRecordWire::TryRead(Packet.GetData(), Packet.Num(), Received) && Received.Num() == 2))
	{
		return false;
	}
	TestTrue(TEXT("Enter"), Received[0].Body == FRTSGarrison::Encode(24, 8));
	TestTrue(TEXT("Leave"), Received[1].Body == Record.Body && Received[1].Version == Record.Version);
	// Shorten the payload and its declared length together so the envelope remains complete.
	Packet[Packet.Num() - Record.Body.Num() - 1] = uint8(Record.Body.Num() - 1);
	Packet.Pop();
	TestFalse(TEXT("Reject a five-byte window"), FRTSNetWorldRecordWire::TryRead(Packet.GetData(), Packet.Num(), Received));
	TestTrue(TEXT("No partial application"), Received.IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSReturnFailureTest, "RTS.Net.Resume.FailureCleanup",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSReturnFailureTest::RunTest(const FString&)
{
	auto Session = MakeShared<FRTSResumeSession>();
	Session->bReturning = true;
	Session->Host.Generation = 2;
	TestTrue(TEXT("Stopped pump still needs cleanup"), Session->NeedsFailureCleanup(2));
	TestFalse(TEXT("Earlier callback cannot cancel replacement"), Session->NeedsFailureCleanup(1));
	Session->bGuestLost = true;
	TestFalse(TEXT("Pump already handled loss"), Session->NeedsFailureCleanup(2));
	Session->bGuestLost = false;
	Session->bReturning = false;
	TestFalse(TEXT("Release supersedes cleanup"), Session->NeedsFailureCleanup(2));
	return true;
}
#endif
