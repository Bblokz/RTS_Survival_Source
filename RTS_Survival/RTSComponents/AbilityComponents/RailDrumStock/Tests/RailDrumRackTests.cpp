// Copyright (C) Bas Blokzijl - All rights reserved.

// The drum rack of the Stromschlepper: order of use, order of refill and the byte the clients get.
#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/ApplyBehaviourAbilityComponent/BehaviourAbilityTypes/BehaviourAbilityTypes.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/RailDrumStock/RailDrumRack.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRailDrumRackTest, "RTS.Units.BreakthroughVariants.RailDrumRack",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FRailDrumRackTest::RunTest(const FString& Parameters)
{
	constexpr int32 NumDrums = 6;
	FRailDrumRack Host;
	FRailDrumRack Guest;
	Host.Fill(NumDrums);
	Guest.Fill(NumDrums);
	TestTrue(TEXT("Starts full"), Host.GetIsFull());
	for (int32 Use = 0; Use < NumDrums; ++Use)
	{
		TestEqual(TEXT("Drums go in the order of the places"), Host.GetNextPlace(), Use);
		Host.Take();
		Guest.SetEmptyPlaces(Host.GetEmptyPlaces());
		TestEqual(TEXT("The guest counts the same drums"), Guest.GetDrumsLeft(), Host.GetDrumsLeft());
	}
	TestTrue(TEXT("Empty after six"), Host.GetIsEmpty());
	Host.Take();
	TestEqual(TEXT("An empty rack gives nothing"), Host.GetDrumsLeft(), 0);
	Host.Refill();
	TestEqual(TEXT("The last place fills up first"), Host.GetNextPlace(), NumDrums - 1);
	for (int32 Extra = 0; Extra < NumDrums + 1; ++Extra)
	{
		Host.Refill();
	}
	TestEqual(TEXT("Never more than its places"), Host.GetDrumsLeft(), NumDrums);
	Host.Fill(12);
	TestEqual(TEXT("At most what one byte can tell"), Host.GetDrumsLeft(), FRailDrumRack::MaxPlaces);

	// Card rows store this number.
	TestEqual(TEXT("RailDrumSwap"), static_cast<int32>(EBehaviourAbilityType::RailDrumSwap), 32);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
