#include "RTSGarrison.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "../Orders/RTSOrderCodec.h"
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
