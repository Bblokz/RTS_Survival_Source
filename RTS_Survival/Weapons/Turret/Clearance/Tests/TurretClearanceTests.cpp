// Copyright (C) Bas Blokzijl - All rights reserved.

// The main gun of the Maus Panzerkreuzer over its deck turrets, and the measured numbers of the T-34/76 Pastukh.
#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "RTS_Survival/Weapons/Turret/Clearance/DeckTurretClearance.h"
#include "RTS_Survival/Weapons/Turret/Clearance/TurretClearanceComponent.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTurretClearanceTest, "RTS.Units.BreakthroughVariants.TurretClearance",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FTurretClearanceTest::RunTest(const FString& Parameters)
{
	constexpr float Tolerance = 0.01f;
	constexpr float FreeMinPitch = -5.f;
	const FDeckTurretClearanceSettings Deck;
	TestEqual(TEXT("Up straight ahead"), Deck.GetLowestMainGunPitch(0.f, FreeMinPitch), 7.f, Tolerance);
	TestEqual(TEXT("Up at 60 to the left"), Deck.GetLowestMainGunPitch(-60.f, FreeMinPitch), 7.f, Tolerance);
	TestEqual(TEXT("Half way at 70"), Deck.GetLowestMainGunPitch(70.f, FreeMinPitch), 1.f, Tolerance);
	TestEqual(TEXT("Same on both sides"), Deck.GetLowestMainGunPitch(-70.f, FreeMinPitch),
	          Deck.GetLowestMainGunPitch(70.f, FreeMinPitch), Tolerance);
	TestEqual(TEXT("Free from 80"), Deck.GetLowestMainGunPitch(80.f, FreeMinPitch), FreeMinPitch, Tolerance);
	TestEqual(TEXT("Free to the rear"), Deck.GetLowestMainGunPitch(180.f, FreeMinPitch), FreeMinPitch, Tolerance);
	TestEqual(TEXT("Never below the gun's own limit"), Deck.GetLowestMainGunPitch(0.f, 10.f), 10.f, Tolerance);

	FDeckTurret Right;
	Right.ClosedArcYaw = 90.f;
	TestTrue(TEXT("A positive yaw closes the right side"), Right.GetClosedDirection().Equals(FVector::RightVector, Tolerance));
	TestEqual(TEXT("A turret without settings is open"), Right.ClosedArcHalfAngle, 0.f);

	// The Pastukh uses these defaults, so a change here changes that tank.
	const FTurretClearanceSettings Pastukh;
	TestEqual(TEXT("MainGunLiftPitch"), Pastukh.MainGunLiftPitch, 28.f);
	TestEqual(TEXT("FullLiftYawFromBack"), Pastukh.FullLiftYawFromBack, 38.f);
	TestEqual(TEXT("NoLiftYawFromBack"), Pastukh.NoLiftYawFromBack, 58.f);
	TestEqual(TEXT("RearGunRoofPitch"), Pastukh.RearGunRoofPitch, 14.f);
	TestEqual(TEXT("GiveWayMainYawFromBack"), Pastukh.GiveWayMainYawFromBack, 85.f);
	TestEqual(TEXT("RearClosedFrontHalfArc"), Pastukh.RearClosedFrontHalfArc, 78.f);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
