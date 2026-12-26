// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "RTS_Survival/Game/Coop/Paris/CoopParisEngine.h"
#include "RTS_Survival/Game/Coop/Paris/Gifts/CoopParisRepair.h"
#include "RTS_Survival/Game/Coop/Paris/Gifts/CoopParisStrike.h"

namespace CoopParisGiftsTestsPrivate
{
	constexpr auto Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopParisStrikeChoiceTest, "RTS.Coop.Paris.Gifts.StrikeChoice",
	CoopParisGiftsTestsPrivate::Flags)

bool FCoopParisStrikeChoiceTest::RunTest(const FString&)
{
	using enum EGlobalAbility;
	TestTrue(TEXT("The barrage"), CoopParisStrike::Choose({}) == GA_Barrage);
	TestTrue(TEXT("The barrage next to the heavy one"), CoopParisStrike::Choose({GA_LargeBarrage}) == GA_Barrage);
	TestTrue(TEXT("The heavy one next to the barrage"), CoopParisStrike::Choose({GA_Barrage}) == GA_LargeBarrage);
	TestTrue(TEXT("Nothing left"), CoopParisStrike::Choose({GA_Barrage, GA_LargeBarrage}) == GA_None);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopParisStrikeRechargeTest, "RTS.Coop.Paris.Gifts.StrikeRecharge",
	CoopParisGiftsTestsPrivate::Flags)

bool FCoopParisStrikeRechargeTest::RunTest(const FString&)
{
	constexpr bool bHeld = true;
	FCoopParisRecharge Recharge;
	Recharge.See(0, false);
	Recharge.See(0, bHeld);
	TestFalse(TEXT("The first charge is no news"), Recharge.Take());
	Recharge.See(180, bHeld);
	Recharge.See(1, bHeld);
	TestFalse(TEXT("Still charging"), Recharge.Take());
	Recharge.See(0, bHeld);
	Recharge.See(0, bHeld);
	TestTrue(TEXT("Ready"), Recharge.Take());
	TestFalse(TEXT("Said once"), Recharge.Take());
	Recharge.See(5, bHeld);
	Recharge.See(0, false);
	Recharge.See(0, bHeld);
	TestFalse(TEXT("Ready while the Arc was lost"), Recharge.Take());
	Recharge.See(5, bHeld);
	Recharge.See(0, bHeld);
	Recharge.See(180, bHeld);
	TestFalse(TEXT("Used again before anybody asked"), Recharge.Take());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopParisRepairTest, "RTS.Coop.Paris.Gifts.Repair",
	CoopParisGiftsTestsPrivate::Flags)

bool FCoopParisRepairTest::RunTest(const FString&)
{
	FCoopParisRepair Repair;
	Repair.RadiusCm = 4000.f;
	Repair.Share = 0.015f;
	Repair.SecondsOutOfCombat = 6.f;
	constexpr float NeverFought = TNumericLimits<float>::Max();
	TestEqual(TEXT("A share of full health"), Repair.GetHealing(100.0, NeverFought, 1000.f), 15.f, 0.01f);
	TestEqual(TEXT("On the edge, just calm"), Repair.GetHealing(4000.0, 6.f, 200.f), 3.f, 0.01f);
	TestEqual(TEXT("Still fighting"), Repair.GetHealing(100.0, 5.9f, 1000.f), 0.f);
	TestEqual(TEXT("Too far away"), Repair.GetHealing(4001.0, NeverFought, 1000.f), 0.f);
	return true;
}

#endif
