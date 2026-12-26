// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "RTS_Survival/Environment/DestructableEnvActor/CrushDestructionTypes/FRTSCrushGate.h"
#include "RTS_Survival/Navigation/RTSNavAgents/ERTSNavAgents.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/ModeAbilityComponent/ModeAbilityTypes.h"
#include "RTS_Survival/Units/Tanks/FrontBlade/FrontArmMotion.h"
#include "RTS_Survival/Units/Tanks/FrontParts/FrontPartMotion.h"
#include "RTS_Survival/Units/Tanks/MineRoller/MineRollerComponent.h"
#include "RTS_Survival/Units/Tanks/SpikedHull/SpikedHullComponent.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFrontPartsCrushClassTest, "RTS.Units.FrontParts.CrushClass",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FFrontPartsCrushClassTest::RunTest(const FString& Parameters)
{
	const auto Check = [this](const TCHAR* const What, const ERTSNavAgents Own, const bool bHasBlade,
	                          const bool bRamBreaksHouses, const ERTSNavAgents Expected)
	{
		TestEqual(What, static_cast<int32>(FRTSCrushGate::GetCrushAgentOf(Own, bHasBlade, bRamBreaksHouses)),
		          static_cast<int32>(Expected));
	};
	Check(TEXT("Plain medium"), ERTSNavAgents::MediumTank, false, false, ERTSNavAgents::MediumTank);
	Check(TEXT("Light with blade"), ERTSNavAgents::LightTank, true, false, ERTSNavAgents::MediumTank);
	Check(TEXT("Medium with blade"), ERTSNavAgents::MediumTank, true, false, ERTSNavAgents::HeavyTank);
	Check(TEXT("Heavy with blade"), ERTSNavAgents::HeavyTank, true, false, ERTSNavAgents::HeavyTank);
	Check(TEXT("Medium with house ram"), ERTSNavAgents::MediumTank, false, true, ERTSNavAgents::HeavyTank);
	Check(TEXT("Soldier"), ERTSNavAgents::Character, true, true, ERTSNavAgents::Character);
	Check(TEXT("No agent"), ERTSNavAgents::NONE, true, true, ERTSNavAgents::NONE);
	// The Yozh has the component without this flag: a new one must never open houses by itself.
	TestFalse(TEXT("A new ram leaves houses alone"), GetDefault<USpikedHullComponent>()->GetBreaksHouses());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFrontPartsArmsTest, "RTS.Units.FrontParts.Arms",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FFrontPartsArmsTest::RunTest(const FString& Parameters)
{
	constexpr float Tolerance = 0.01f;
	TestEqual(TEXT("At rest"), RTSFrontParts::GetArmDegrees(FVector2D(300.0, -80.0), 0.0), 0.f, Tolerance);
	TestEqual(TEXT("Half the length up"), RTSFrontParts::GetArmDegrees(FVector2D(100.0, 0.0), 50.0), 30.f, Tolerance);
	TestTrue(TEXT("Lower ground"), RTSFrontParts::GetArmDegrees(FVector2D(300.0, -80.0), -20.0) < 0.f);
	TestTrue(TEXT("Out of reach stays a number"),
	         FMath::IsFinite(RTSFrontParts::GetArmDegrees(FVector2D(100.0, 0.0), 500.0)));

	TestTrue(TEXT("Reverse"), RTSFrontParts::GetIsForcedUp(false, -100.f, 0.f));
	TestTrue(TEXT("Turn on the spot"), RTSFrontParts::GetIsForcedUp(false, 0.f, 20.f));
	TestFalse(TEXT("Drive a bend"), RTSFrontParts::GetIsForcedUp(true, 300.f, 20.f));
	TestTrue(TEXT("Stop after reverse"), RTSFrontParts::GetIsForcedUp(true, 0.f, 0.f));
	TestFalse(TEXT("Stop after forward"), RTSFrontParts::GetIsForcedUp(false, 0.f, 0.f));

	FFrontArmSettings LowArms;
	LowArms.MaxRaise = 4.f;
	TestTrue(TEXT("Raised never looks lowered"), LowArms.GetHighestDownDegrees() < LowArms.MaxRaise);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFrontPartsMineRollerTest, "RTS.Units.FrontParts.MineRollerBoxes",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FFrontPartsMineRollerTest::RunTest(const FString& Parameters)
{
	// The King Tiger's two rollers with the gap between them.
	TArray<FMineRollerSet> Rollers;
	Rollers.SetNum(2);
	Rollers[0].Shape.AxleLocation = FVector(488.0, -146.5, 63.6);
	Rollers[1].Shape.AxleLocation = FVector(488.0, 146.5, 63.6);
	for (FMineRollerSet& Roller : Rollers)
	{
		Roller.Shape.HalfWidth = 54.f;
	}
	const FVector Gap(500.0, 0.0, 20.0);
	const TArray<FBox> Whole = UMineRollerComponent::BuildSweepBoxes(Rollers, true);
	TestEqual(TEXT("One box over the whole width"), Whole.Num(), 1);
	TestTrue(TEXT("The gap counts"), Whole.Num() == 1 && Whole[0].IsInside(Gap));
	const TArray<FBox> Apart = UMineRollerComponent::BuildSweepBoxes(Rollers, false);
	TestEqual(TEXT("One box per roller"), Apart.Num(), 2);
	TestFalse(TEXT("The gap does not count"),
	          Apart.ContainsByPredicate([&Gap](const FBox& Box) { return Box.IsInside(Gap); }));
	TestEqual(TEXT("No rollers, no box"), UMineRollerComponent::BuildSweepBoxes({}, true).Num(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFrontPartsEnumKeysTest, "RTS.Units.FrontParts.EnumKeys",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FFrontPartsEnumKeysTest::RunTest(const FString& Parameters)
{
	// Blueprints and the button table store this number; a value put before it would silently change it.
	TestEqual(TEXT("MinePloughDown"), static_cast<int32>(EModeAbilityType::MinePloughDown), 7);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
