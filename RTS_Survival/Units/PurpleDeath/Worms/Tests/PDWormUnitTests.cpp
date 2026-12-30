// Copyright (C) Bas Blokzijl - All rights reserved.
// Tests of the worms as units, without a map: their numbers, when the Burrower comes up, and the ripple above it.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "RTS_Survival/Game/GameState/CPPGameState.h"
#include "RTS_Survival/Units/PurpleDeath/Worms/PDBurrowPlan.h"
#include "RTS_Survival/Units/PurpleDeath/Worms/PDDrillTouch.h"
#include "RTS_Survival/Units/PurpleDeath/Worms/PDRipple.h"
#include "RTS_Survival/Units/PurpleDeath/Worms/PDTow.h"
#include "RTS_Survival/Units/PurpleDeath/Worms/PDWormData.h"
#include "RTS_Survival/Units/PurpleDeath/Worms/PDWormNumbers.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponNameConversion.h"

namespace PDWormUnitTestsPrivate
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;
	constexpr float Step = 0.1f;

	struct FWorm
	{
		const TCHAR* Name;
		ETankSubtype Subtype;
		ETankSubtype Beside;
		EWeaponName Weapon;
		FName WeaponText;
	};

	const FWorm Worms[] = {
		{TEXT("Burrower"), ETankSubtype::Tank_PD_Burrower, ETankSubtype::Tank_PzIII_M, EWeaponName::PD_BurrowerBite,
			TEXT("PD_BurrowerBite")},
		{TEXT("Reclaimer"), ETankSubtype::Tank_PD_Reclaimer, ETankSubtype::Tank_PzI_Harvester,
			EWeaponName::PD_ReclaimerBite, TEXT("PD_ReclaimerBite")},
		{TEXT("Lasher"), ETankSubtype::Tank_PD_Lasher, ETankSubtype::Tank_PzIII_M, EWeaponName::PD_LasherStylet,
			TEXT("PD_LasherStylet")},
		{TEXT("RootRunner"), ETankSubtype::Tank_PD_RootRunner, ETankSubtype::Tank_PzII_Luchs,
			EWeaponName::PD_RootRunnerDrill, TEXT("PD_RootRunnerDrill")}};

	/** @return Seconds until the plan is in the phase, or a negative number when it never gets there. */
	float RunUntil(FPDBurrowPlan& Plan, const FPDBurrowLook& Look, const EPDBurrowPhase Phase, const float MostSeconds)
	{
		for (float Seconds = Step; Seconds <= MostSeconds; Seconds += Step)
		{
			if (Plan.Update(Look, Step) == Phase)
			{
				return Seconds;
			}
		}
		return -1.f;
	}

	FPDBurrowLook MakeLook(const bool bHasPrey, const bool bStands, const bool bIsFreeAbove = true)
	{
		constexpr float LongStill = 5.f;
		FPDBurrowLook Look;
		Look.bHasPrey = bHasPrey;
		Look.SecondsStill = bStands ? LongStill : 0.f;
		Look.bIsFreeAbove = bIsFreeAbove;
		return Look;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDWormTablesTest, "RTS.PurpleDeath.Worms.Tables", PDWormUnitTestsPrivate::Flags)

bool FPDWormTablesTest::RunTest(const FString& Parameters)
{
	using namespace PDWormUnitTestsPrivate;
	ACPPGameState* const Tables = GetMutableDefault<ACPPGameState>();
	for (const FWorm& Worm : Worms)
	{
		TestTrue(FString(Worm.Name) + TEXT(": the name of its weapon is a weapon"),
			Global_GetWeaponNameFromFName(Worm.WeaponText) == Worm.Weapon);
		for (const int32 Player : {1, 2})
		{
			const FTankData Data = Tables->GetTankDataOfPlayer(Player, Worm.Subtype);
			const FTankData Beside = Tables->GetTankDataOfPlayer(Player, Worm.Beside);
			const FWeaponData* const Weapon = Tables->GetWeaponDataOfPlayer(Player, Worm.Weapon);
			if (not TestNotNull(FString(Worm.Name) + TEXT(": it has a weapon"), Weapon))
			{
				return false;
			}
			AddInfo(FString::Printf(TEXT("%s P%d: health %.0f (beside %.0f), %.0f km/h (%.0f), turn %.0f (%.0f), sight %.0f, ")
				TEXT("bite %.0f every %.1f s = %.0f/s, through %.0f mm"), Worm.Name, Player, Data.MaxHealth, Beside.MaxHealth,
				Data.VehicleMaxSpeedKmh, Beside.VehicleMaxSpeedKmh, Data.VehicleRotationSpeed, Beside.VehicleRotationSpeed,
				Data.VisionRadius, Weapon->BaseDamage, Weapon->BaseCooldown, Weapon->BaseDamage / Weapon->BaseCooldown,
				Weapon->ArmorPen));
			TestTrue(FString(Worm.Name) + TEXT(": its health is near that of its neighbour"),
				Data.MaxHealth > 0.5f * Beside.MaxHealth && Data.MaxHealth < 1.25f * Beside.MaxHealth);
			TestTrue(FString(Worm.Name) + TEXT(": it has to touch"), Weapon->Range < 400.f);
			TestTrue(FString(Worm.Name) + TEXT(": it can be ordered"), Data.Abilities.Num() == Beside.Abilities.Num());
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDBurrowPlanTest, "RTS.PurpleDeath.Worms.BurrowPlan", PDWormUnitTestsPrivate::Flags)

bool FPDBurrowPlanTest::RunTest(const FString& Parameters)
{
	using namespace PDWormUnitTestsPrivate;
	using namespace PDWormNumbers::Burrower;
	FPDBurrowPlan Plan;
	TestTrue(TEXT("It starts below and cannot be hit"), Plan.GetPhase() == EPDBurrowPhase::Below && not Plan.GetIsExposed());
	TestTrue(TEXT("It stays below without prey"), RunUntil(Plan, MakeLook(false, true), EPDBurrowPhase::Rises, 10.f) < 0.f);
	TestTrue(TEXT("It does not come up while it drives"),
		RunUntil(Plan, MakeLook(true, false), EPDBurrowPhase::Rises, 10.f) < 0.f);
	TestTrue(TEXT("It does not come up through something"),
		RunUntil(Plan, MakeLook(true, true, false), EPDBurrowPhase::Rises, 10.f) < 0.f);

	TestTrue(TEXT("It rises beside its prey"), RunUntil(Plan, MakeLook(true, true), EPDBurrowPhase::Rises, 1.f) > 0.f);
	TestTrue(TEXT("It can be hit before it bites"), Plan.GetIsExposed() && Plan.GetIsOut() && not Plan.GetMayBite());
	TestEqual(TEXT("It needs its time to rise"), RunUntil(Plan, MakeLook(true, true), EPDBurrowPhase::Up, 5.f), RiseSeconds,
		1.5f * Step);
	TestTrue(TEXT("Then it bites"), Plan.GetMayBite());
	TestTrue(TEXT("It stays up while it has prey"), RunUntil(Plan, MakeLook(true, true), EPDBurrowPhase::Dives, 20.f) < 0.f);

	TestEqual(TEXT("It waits a little for the next prey"),
		RunUntil(Plan, MakeLook(false, true), EPDBurrowPhase::Dives, 10.f), WaitUpSeconds, 1.5f * Step);
	TestTrue(TEXT("It can still be hit on its way down"), Plan.GetIsExposed() && not Plan.GetIsOut() && not Plan.GetMayBite());
	TestEqual(TEXT("It needs its time to dive"), RunUntil(Plan, MakeLook(true, true), EPDBurrowPhase::Below, 5.f), DiveSeconds,
		1.5f * Step);

	(void)RunUntil(Plan, MakeLook(true, true), EPDBurrowPhase::Up, 5.f);
	TestTrue(TEXT("An order to move sends it down at once"), Plan.Update(MakeLook(true, false), Step) == EPDBurrowPhase::Dives);

	FPDBurrowLook Blocked = MakeLook(true, true);
	Blocked.bMustGo = true;
	(void)RunUntil(Plan, Blocked, EPDBurrowPhase::Below, 5.f);
	TestTrue(TEXT("It does not come up on its way elsewhere, not even when something stops it beside prey"),
		RunUntil(Plan, Blocked, EPDBurrowPhase::Rises, 10.f) < 0.f);
	(void)RunUntil(Plan, MakeLook(true, true), EPDBurrowPhase::Up, 5.f);
	TestTrue(TEXT("Up, an order to go sends it down while it still stands"), Plan.Update(Blocked, Step) == EPDBurrowPhase::Dives);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDRippleTest, "RTS.PurpleDeath.Worms.Ripple", PDWormUnitTestsPrivate::Flags)

bool FPDRippleTest::RunTest(const FString& Parameters)
{
	constexpr float Frame = 1.f / 30.f;
	constexpr float Speed = PDWormNumbers::Burrower::MaxSpeedKmh / 0.036f;
	FPDRipple Ripple;
	FVector Head = FVector::ZeroVector;
	const auto GetHighest = [&Ripple]
	{
		float Highest = 0.f;
		for (const FPDRipple::FMound& Mound : Ripple.GetMounds())
		{
			Highest = FMath::Max(Highest, Mound.Height);
		}
		return Highest;
	};
	for (int32 Index = 0; Index < 150; ++Index)
	{
		Head.X += Speed * Frame;
		Ripple.Update(Head, true, Frame);
	}
	const TArray<FPDRipple::FMound>& Mounds = Ripple.GetMounds();
	AddInfo(FString::Printf(TEXT("Ripple: %d mounds over %.0f cm at full speed"), Mounds.Num(),
		FVector::Dist2D(Mounds[0].Place, Mounds.Last().Place)));
	TestTrue(TEXT("It shows at full speed"), GetHighest() > 0.9f);
	TestTrue(TEXT("Its head is above the unit"), FVector::Dist2D(Mounds.Last().Place, Head) < 1.5f * FPDRipple::Spacing);
	TestTrue(TEXT("The row is no longer than it may be"), Mounds.Num() <= FPDRipple::MaxMounds);
	TestTrue(TEXT("Its end has sunk"), Mounds[0].Height < 0.1f);
	for (int32 Index = 1; Index < Mounds.Num(); ++Index)
	{
		TestTrue(TEXT("No gap in the row"), FVector::Dist2D(Mounds[Index - 1].Place, Mounds[Index].Place) < 1.6f * FPDRipple::Spacing);
	}

	float Lowest = 1.f;
	for (int32 Index = 0; Index < 300; ++Index)
	{
		Ripple.Update(Head, true, Frame);
		Lowest = FMath::Min(Lowest, GetHighest());
	}
	TestTrue(TEXT("Standing still it can always be seen"), Lowest > 0.6f);
	TestTrue(TEXT("Standing still it is no longer a row"), Mounds.Num() == 1);

	for (int32 Index = 0; Index < 150; ++Index)
	{
		Ripple.Update(Head, false, Frame);
	}
	TestTrue(TEXT("Nothing is left when it is gone"), Mounds.IsEmpty());
	Ripple.Update(Head, true, Frame);
	Ripple.Update(Head + FVector(50000.0, 0.0, 0.0), true, Frame);
	TestTrue(TEXT("No row to a place where it was put"), Mounds.Num() == 2);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDDrillTouchTest, "RTS.PurpleDeath.Worms.DrillTouch", PDWormUnitTestsPrivate::Flags)

bool FPDDrillTouchTest::RunTest(const FString& Parameters)
{
	constexpr float Frame = 0.05f;
	constexpr float Near = 20.f;
	constexpr float OtherSideOfTurn = 110.f;
	constexpr float FarOff = 300.f;
	FPDDrillTouch Touch;
	const auto Run = [&Touch](const float Gap, const float Seconds)
	{
		for (float Passed = 0.f; Passed < Seconds; Passed += Frame)
		{
			Touch.Update(Gap, Frame);
		}
		return Touch.GetTouches();
	};
	TestFalse(TEXT("Nothing before the mouth is there"), Run(OtherSideOfTurn, 5.f));
	TestTrue(TEXT("The mouth on the plate touches"), Run(Near, Frame));
	TestTrue(TEXT("The rest of its turn counts too"), Run(OtherSideOfTurn, 0.8f));
	TestTrue(TEXT("Again at the plate"), Run(Near, Frame));
	TestFalse(TEXT("A mouth that does not come back has lost it"), Run(OtherSideOfTurn, 1.5f));
	(void)Run(Near, Frame);
	TestFalse(TEXT("A mouth that goes away has lost it at once"), Run(FarOff, Frame));
	(void)Run(Near, Frame);
	const FVector Man(500.0, 0.0, 90.0);
	const auto GetGap = [&Man](const FVector& Neck, const FVector& Mouth)
	{
		constexpr float HalfHeight = 90.f;
		constexpr float Radius = 35.f;
		return FPDDrillTouch::GetGapToSoldier(Neck, Mouth, Man, HalfHeight, Radius);
	};
	TestEqual(TEXT("A head through the man touches him"), GetGap(FVector(400.0, 0.0, 60.0), FVector(600.0, 0.0, 60.0)), 0.f);
	TestEqual(TEXT("A mouth over his head is as far off as it is above him"),
		GetGap(FVector(500.0, 0.0, 300.0), FVector(500.0, 0.0, 200.0)), 20.f, 0.5f);
	TestEqual(TEXT("Beside him"), GetGap(FVector(400.0, 135.0, 60.0), FVector(520.0, 135.0, 60.0)), 100.f, 0.5f);
	Touch.Restart();
	TestFalse(TEXT("Other prey has to be touched first"), Run(OtherSideOfTurn, Frame));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDWormTowTest, "RTS.PurpleDeath.Worms.Tow", PDWormUnitTestsPrivate::Flags)

bool FPDWormTowTest::RunTest(const FString& Parameters)
{
	constexpr float Length = 600.f;
	FPDTow Tow;
	// The load lies in front of the one that pulls it, which then goes away sideways.
	Tow.Start(FVector::ZeroVector, FTransform(FRotator(0.f, 30.f, 0.f), FVector(Length, 0.f, 50.f)));
	Tow.SetGroundAtStart(20.f);
	FVector Puller = FVector::ZeroVector;
	float MostStep = 0.f;
	float MostTurn = 0.f;
	for (int32 Index = 0; Index < 400; ++Index)
	{
		const FTransform Before = Tow.GetLoad();
		Puller += FVector(0.f, 10.f, 0.f);
		const FTransform& Load = Tow.Update(Puller);
		MostStep = FMath::Max(MostStep, FVector::Dist2D(Before.GetLocation(), Load.GetLocation()));
		MostTurn = FMath::Max(MostTurn, FMath::Abs(FMath::FindDeltaAngleDegrees(Before.Rotator().Yaw, Load.Rotator().Yaw)));
		TestTrue(TEXT("Never farther away than its line"), FVector::Dist2D(Puller, Load.GetLocation()) < Length + 1.f);
	}
	TestTrue(TEXT("It never moves faster than what pulls it"), MostStep <= 10.1f);
	TestTrue(TEXT("It turns smoothly"), MostTurn < 2.f);
	TestTrue(TEXT("In the end it is right behind"), FMath::Abs(Tow.GetLoad().GetLocation().X) < 20.f);
	// The line turned from -X to +Y, a quarter back.
	TestTrue(TEXT("It has turned with the line"),
		FMath::Abs(FMath::FindDeltaAngleDegrees(Tow.GetLoad().Rotator().Yaw, 30.f - 90.f)) < 5.f);
	Tow.SetGround(120.f);
	TestTrue(TEXT("It keeps its height over the ground"), FMath::IsNearlyEqual(Tow.GetLoad().GetLocation().Z, 150.0, 0.1));
	const FVector Rest = Tow.GetLoad().GetLocation();
	Tow.Update(Rest + FVector(0.f, 0.5f * Length, 0.f));
	TestTrue(TEXT("It is never pushed"), Tow.GetLoad().GetLocation().Equals(Rest));
	return true;
}

#endif
