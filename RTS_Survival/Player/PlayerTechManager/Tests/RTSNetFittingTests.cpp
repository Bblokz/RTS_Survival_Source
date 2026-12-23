// Copyright (C) Bas Blokzijl - All rights reserved.

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "RTS_Survival/Enemy/DugInContactWarning/RTSContactLines.h"
#include "RTS_Survival/Units/Tanks/Net/RTSNetFittings.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetFittingTest, "RTS.Net.Events.VehicleFittings",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetFittingTest::RunTest(const FString& Parameters)
{
	using namespace RTSNetFittings;
	FLayout Host;
	Host.Flags = Armor | Cell | HullFlame | Swapped | HarvestRate | RecoveryYard | Skirts;
	constexpr uint8 Pick = 3;
	Host.Slots.Add(RTSNetFittings::FSlot{0, Rider, Pick});
	Host.Slots.Add(RTSNetFittings::FSlot{0, Lamp | Flame, 0});
	uint8 Sent[Capacity] = {};
	const int32 Size = Host.Pack(MakeArrayView(Sent));
	TestEqual(TEXT("Length excludes itself"), int32(Sent[0]), Size - 1);
	FLayout Guest;
	if (not TestTrue(TEXT("A rider may precede fixed mount zero"), Guest.Unpack(MakeArrayView(Sent, Size))))
	{
		return false;
	}
	const RTSNetFittings::FSlot* const Mounted = Guest.FindSlot(0, Rider);
	TestTrue(TEXT("Rider class survives swap"), Mounted && Mounted->ClassIndex == Pick);
	uint8 Observed[Capacity] = {};
	TestEqual(TEXT("Paused read size"), Guest.Pack(MakeArrayView(Observed)), Size);
	TestTrue(TEXT("Paused read order and flags"), FMemory::Memcmp(Sent, Observed, Size) == 0);
	TestFalse(TEXT("Reject truncation"), Guest.Unpack(MakeArrayView(Sent, Size - 1)));
	Host.Slots[0].Flags = 0;
	Host.Pack(MakeArrayView(Sent));
	TestFalse(TEXT("Reject duplicate socket"), Guest.Unpack(MakeArrayView(Sent, Size)));
	Host.Slots.Reset();
	Host.Flags = 0;
	const int32 Empty = Host.Pack(MakeArrayView(Sent));
	TestTrue(TEXT("Unmount clears the last rider"), Guest.Unpack(MakeArrayView(Sent, Empty)) && Guest.Slots.IsEmpty());
	for (int32 Index = 0; Index < MaxTurrets; ++Index)
	{
		Host.Slots.Add(RTSNetFittings::FSlot{uint8(Index), 0, 0});
	}
	TestEqual(TEXT("Largest layout"), Host.Pack(MakeArrayView(Sent)), Capacity);
	TestTrue(TEXT("Largest layout reads back"), Guest.Unpack(MakeArrayView(Sent)));
	Host.Slots.AddDefaulted();
	TestEqual(TEXT("No partial layouts"), Host.Pack(MakeArrayView(Sent)), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSAmbushLineTest, "RTS.Net.Events.AmbushLines",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSAmbushLineTest::RunTest(const FString& Parameters)
{
	constexpr int32 LastLine = MAX_uint16 - 1;
	constexpr int32 Choices[] = {INDEX_NONE, 0, 1, LastLine};
	for (const int32 Crew : Choices)
	{
		for (const int32 Advisor : Choices)
		{
			const int32 Pair = RTSContactLines::Pack(Crew, Advisor);
			TestEqual(TEXT("Crew including missing line"), RTSContactLines::Crew(Pair), Crew);
			TestEqual(TEXT("Advisor including missing line"), RTSContactLines::Advisor(Pair), Advisor);
		}
	}
	return true;
}

#endif
