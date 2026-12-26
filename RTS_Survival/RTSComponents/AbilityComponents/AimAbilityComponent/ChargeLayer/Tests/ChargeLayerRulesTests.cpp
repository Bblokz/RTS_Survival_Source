// Copyright (C) Bas Blokzijl - All rights reserved.

// The heavy charge layer: walls in front of it, places it cannot reach, and arms that are called back.
#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/AimAbilityComponent/AimAbilityTypes/AimAbilityTypes.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/AimAbilityComponent/ChargeLayer/ChargeLayerAimAbilityComponent.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/AimAbilityComponent/ChargeLayer/ChargeLayerRules.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FChargeLayerRulesTest, "RTS.Units.BreakthroughVariants.ChargeLayerRules",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FChargeLayerRulesTest::RunTest(const FString& Parameters)
{
	using namespace ChargeLayerRules;
	constexpr float Wanted = 293.f;
	constexpr float Least = 235.f;
	TestEqual(TEXT("Free way: where the arms reach"), GetPlaceDistance(Wanted, Wanted, Least).Get(0.f), Wanted);
	TestEqual(TEXT("Wall ahead: in front of the wall"), GetPlaceDistance(Wanted, 250.f, Least).Get(0.f), 250.f);
	TestFalse(TEXT("Wall against the bow: no charge"), GetPlaceDistance(Wanted, 200.f, Least).IsSet());

	constexpr float BlastRadius = 900.f;
	TestTrue(TEXT("Stuck in front of a building"), GetMayLayFromHere(600.f, BlastRadius));
	TestFalse(TEXT("Stuck far away"), GetMayLayFromHere(2000.f, BlastRadius));

	TestTrue(TEXT("Straight ahead"), GetIsFacing(0.f, FVector2D(300.0, 0.0)));
	TestTrue(TEXT("Across the 180 degree seam"), GetIsFacing(179.f, FVector2D(-300.0, -5.0)));
	TestFalse(TEXT("Beside the vehicle"), GetIsFacing(0.f, FVector2D(0.0, 300.0)));
	TestFalse(TEXT("Behind the vehicle"), GetIsFacing(0.f, FVector2D(-300.0, 0.0)));
	TestTrue(TEXT("Under the vehicle: no turning on the spot"), GetIsFacing(0.f, FVector2D(-20.0, 10.0)));

	TestEqual(TEXT("Called back at once"), GetRaiseStartShare(0.f), 1.f);
	TestEqual(TEXT("Called back with the arms down"), GetRaiseStartShare(1.f), 0.f);

	// Card rows and clients store these numbers.
	TestEqual(TEXT("LayHeavyCharge"), static_cast<int32>(EAimAbilityType::LayHeavyCharge), 10);
	TestEqual(TEXT("LoweringArms"), static_cast<int32>(EChargeLayerStep::LoweringArms), 0);
	TestEqual(TEXT("ChargeBlewUpOnArms"), static_cast<int32>(EChargeLayerStep::ChargeBlewUpOnArms), 5);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
