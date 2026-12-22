// Copyright (C) Bas Blokzijl - All rights reserved.

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "RTS_Survival/Game/Net/Events/RTSNetCues.h"
#include "RTS_Survival/Game/Net/Events/RTSNetEventPlayers.h"
#include "RTS_Survival/Game/Net/Events/RTSNetEventWire.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetCueWireTest, "RTS.Net.Events.Cues",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetCueWireTest::RunTest(const FString& Parameters)
{
	constexpr int32 Forms = 8;
	for (uint8 Kind = 1; Kind < uint8(ERTSNetCue::Count); ++Kind)
	{
		for (int32 Form = 0; Form < Forms; ++Form)
		{
			FRTSNetCue Cue;
			Cue.Kind = ERTSNetCue(Kind);
			Cue.Param = uint8(Kind * 7);
			Cue.Amount = (Form & 1) ? -1234567 : 0;
			if (Form & 2)
			{
				Cue.Point = FVector(100, -200, 300);
			}
			if (Form & 4)
			{
				Cue.End = FVector(-5000, 7000, 80);
			}
			FRTSNetEvent Event;
			FRTSNetCue Result;
			Event.Type = (Kind & 1) ? ERTSNetEventType::UnitCue : ERTSNetEventType::SoftCue;
			TestTrue(TEXT("pack"), FRTSNetCues::Pack(Cue, Event));
			TestTrue(TEXT("a cue without a unit"), FRTSNetEventWire::Valid(Event));
			Event.Address.Id = 42;
			TestTrue(TEXT("a cue of a unit"), FRTSNetEventWire::Valid(Event));
			TestTrue(TEXT("unpack"), FRTSNetCues::Unpack(Event, Result));
			TestTrue(TEXT("same values"), Result.Kind == Cue.Kind && Result.Param == Cue.Param && Result.Amount == Cue.Amount
				&& Result.Point.IsSet() == Cue.Point.IsSet() && Result.End.IsSet() == Cue.End.IsSet());
			TestTrue(TEXT("same places"), Result.Point.Get(FVector::ZeroVector).Equals(Cue.Point.Get(FVector::ZeroVector), 2)
				&& Result.End.Get(FVector::ZeroVector).Equals(Cue.End.Get(FVector::ZeroVector), 2));
			++Event.Size;
			TestFalse(TEXT("trailing byte refused"), FRTSNetEventWire::Valid(Event));
		}
	}
	FRTSNetEvent Event;
	FRTSNetCue Bad;
	TestFalse(TEXT("no kind"), FRTSNetCues::Pack(Bad, Event));
	Bad.Kind = ERTSNetCue::Count;
	TestFalse(TEXT("unknown kind"), FRTSNetCues::Pack(Bad, Event));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetLookFieldBitsTest, "RTS.Net.Events.LookFieldBits",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetLookFieldBitsTest::RunTest(const FString& Parameters)
{
	constexpr int32 FirstByteFields = 7;
	for (int32 Field = 0; Field < int32(ERTSNetLookField::Count); ++Field)
	{
		FRTSNetEvent Event;
		Event.Type = ERTSNetEventType::Look;
		Event.Body[0] = uint8(1 << FMath::Min(Field, FirstByteFields));
		Event.Body[1] = uint8(1 << FMath::Max(Field - FirstByteFields, 0));
		TestEqual(TEXT("every field has a key of its own"), int32(Event.SubKey()), Field);
	}
	return true;
}

#endif
