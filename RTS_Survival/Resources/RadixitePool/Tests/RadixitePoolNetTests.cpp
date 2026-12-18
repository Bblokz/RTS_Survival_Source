// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"
#include "RTS_Survival/Resources/RadixitePool/RadixitePoolCrystalsComponent.h"
#include "RTS_Survival/Resources/RadixitePool/RadixitePoolRolls.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetPoolRollTest, "RTS.Net.State.Pools.Rolls",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetPoolRollTest::RunTest(const FString& Parameters)
{
	auto* const Host = NewObject<URadixitePoolCrystalsComponent>();
	auto* const Client = NewObject<URadixitePoolCrystalsComponent>();
	constexpr int32 Slots = 8;
	for (auto* Pool : {Host, Client})
	{
		Pool->M_PoolIdentity = TEXT("/Game/Test:Pool_2");
		Pool->bM_SnapSlotsToGround = false;
		for (int32 Index = 0; Index < Slots; ++Index)
		{
			Pool->M_CrystalSlots.Emplace(FRotator(0, Index * 30, 0), FVector(400 * Index, 30, 10), FVector(1 + Index * 0.1));
		}
		Pool->InitSlotLayout(FTransform(FRotator(0, 60, 0), FVector(51, 22, 400)));
	}
	const TArray<float> Weights = {1.f, 2.f, 3.f};
	for (int32 Index = 0; Index < Slots; ++Index)
	{
		const auto& First = Host->M_SlotStates[Index];
		const auto& Second = Client->M_SlotStates[Index];
		TestEqual(TEXT("place"), First.WorldLocation, Second.WorldLocation);
		TestEqual(TEXT("yaw"), First.WorldRotation.Yaw, Second.WorldRotation.Yaw);
		TestEqual(TEXT("scale"), First.FullScale, Second.FullScale);
		TestEqual(TEXT("delay"), Host->M_Regrowth.RegrowDelaySeconds, Client->M_Regrowth.RegrowDelaySeconds);
		TestEqual(TEXT("duration"), Host->M_Regrowth.GrowSeconds, Client->M_Regrowth.GrowSeconds);
		const FRandomStream Left(Host->GetCrystalSeed(Index, 2));
		const FRandomStream Right(Client->GetCrystalSeed(Index, 2));
		TestEqual(TEXT("variant"), FRadixitePoolRolls::PickMesh(Weights, Left), FRadixitePoolRolls::PickMesh(Weights, Right));
		TestEqual(TEXT("mesh scale"), Left.FRandRange(0.5f, 1.5f), Right.FRandRange(0.5f, 1.5f));
		TestEqual(TEXT("tilt"), Left.FRand(), Right.FRand());
		const uint32 Roll = FRandomStream(Host->GetCrystalSeed(Index, 2)).GetUnsignedInt();
		TestTrue(TEXT("new generation"), Roll != FRandomStream(Host->GetCrystalSeed(Index, 3)).GetUnsignedInt());
		TestTrue(TEXT("other slot"), Roll != FRandomStream(Host->GetCrystalSeed(Index + 1, 2)).GetUnsignedInt());
	}
	return true;
}
#endif
