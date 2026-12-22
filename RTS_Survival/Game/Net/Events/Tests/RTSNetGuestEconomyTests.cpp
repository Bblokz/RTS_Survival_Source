// Copyright (C) Bas Blokzijl - All rights reserved.

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "RTS_Survival/Game/Net/Events/RTSNetCues.h"
#include "RTS_Survival/Game/Net/Events/RTSNetEventPlayers.h"
#include "RTS_Survival/Game/Net/Events/RTSNetEventWire.h"
#include "RTS_Survival/Player/SellMode/RTSSalePresentation.h"
#include "RTS_Survival/Resources/Harvester/HarvesterText.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSGuestRefundTest, "RTS.Net.Events.Guest.SaleRefund",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSGuestRefundTest::RunTest(const FString& Parameters)
{
	using namespace RTSSalePresentation;
	constexpr int32 Count = 2;
	constexpr int32 LastIndex = Count - 1;
	constexpr int32 Metal = 100000;
	constexpr int32 Fuel = 75;
	FRTSNetCue Line;
	Line.Kind = ERTSNetCue::SaleRefund;
	Line.Param = uint8(ERTSResourceType::Resource_Metal);
	Line.Amount = Metal;
	Line.Point = FVector(-200, 80, 120);
	Line.End = FVector(MAX_uint16, Count, LastIndex) * GridUnit;
	FRTSNetEvent Event;
	Event.Type = ERTSNetEventType::UnitCue;
	FRTSNetCue Received;
	if (not TestTrue(TEXT("location-only refund fits"), FRTSNetCues::Pack(Line, Event))
		|| not TestTrue(TEXT("valid refund"), FRTSNetEventWire::Valid(Event))
		|| not TestTrue(TEXT("refund decodes"), FRTSNetCues::Unpack(Event, Received)))
	{
		return false;
	}
	TestTrue(TEXT("order survives position quantisation"), Received.End.IsSet() && Received.End == Line.End);
	FRefund Refund;
	TestFalse(TEXT("last arrived first"), Refund.Add(Received));
	TestFalse(TEXT("duplicate does not complete the popup"), Refund.Add(Received));
	Line.Param = uint8(ERTSResourceType::Resource_Fuel);
	Line.Amount = Fuel;
	Line.End = FVector(MAX_uint16, Count, Count) * GridUnit;
	TestFalse(TEXT("reject out of range line"), Refund.Add(Line));
	Line.End = FVector(MAX_uint16, Count, 0) * GridUnit;
	if (not TestTrue(TEXT("one complete popup"), Refund.Add(Line)) || Refund.Lines.Num() != Count)
	{
		return false;
	}
	TestEqual(TEXT("first line follows host order"), Refund.Lines[0].Value, Fuel);
	TestEqual(TEXT("full income amount"), Refund.Lines[LastIndex].Value, Metal);
	TestTrue(TEXT("resource retained"), Refund.Lines[LastIndex].Key == ERTSResourceType::Resource_Metal);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSGuestHarvesterTextTest, "RTS.Net.Events.Guest.HarvesterText",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSGuestHarvesterTextTest::RunTest(const FString& Parameters)
{
	using namespace HarvesterText;
	TestEqual(TEXT("no drop-off"), FString(Warning(EMessage::NoDropOff)), FString(TEXT("No Drop-Offs Available!")));
	TestEqual(TEXT("queue"), FString(Warning(EMessage::Waiting)), FString(TEXT("Waiting for Drop-Off")));
	TestEqual(TEXT("full"), FString(Warning(EMessage::StorageFull)), FString(TEXT("Waiting for Drop-Off: Storage Full")));
	for (const auto Resource : {ERTSResourceType::Resource_Radixite, ERTSResourceType::Resource_Metal})
	{
		const uint8 Message = DumpId(Resource);
		TestTrue(TEXT("dump does not select a warning"), Warning(EMessage(Message)) == nullptr);
		TestEqual(TEXT("dump resource round trip"), int32(Message) - int32(EMessage::Dumped), int32(Resource));
	}
	return true;
}

#endif
