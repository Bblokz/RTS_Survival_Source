// Copyright (C) Bas Blokzijl - All rights reserved.
// Tests without a map: the way is followed and never gone back on, the hull swings into line, and home is chosen.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "PDAbility_Haul.h"

namespace PDAbilityHaulTestStatics
{
	constexpr float CloseEnough = 0.1f;
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDAbilityHaulTest, "RTS.PurpleDeath.Abilities.Haul", PDAbilityHaulTestStatics::Flags)

bool FPDAbilityHaulTest::RunTest(const FString& Parameters)
{
	using namespace PDAbilityHaulTestStatics;
	// East, then a corner to the south.
	const TArray<FVector> Way = {FVector(0, 0, 0), FVector(1000, 0, 0), FVector(1000, 1000, 0)};

	TestEqual(TEXT("Beside the first leg"),
	          PDHaulRules::DistanceAlong(Way, FVector(500, 50, 80), 0.f, 600.f), 500.f, CloseEnough);
	TestEqual(TEXT("Past the corner"),
	          PDHaulRules::DistanceAlong(Way, FVector(1050, 300, 0), 900.f, 600.f), 1300.f, CloseEnough);
	TestEqual(TEXT("It never goes back"),
	          PDHaulRules::DistanceAlong(Way, FVector(100, 0, 0), 500.f, 600.f), 500.f, CloseEnough);
	TestEqual(TEXT("It does not jump further than it looks"),
	          PDHaulRules::DistanceAlong(Way, FVector(1000, 900, 0), 0.f, 600.f), 600.f, CloseEnough);

	TestTrue(TEXT("A point after the corner"), PDHaulRules::PointAt(Way, 1300.f).Equals(FVector(1000, 300, 0), CloseEnough));
	TestTrue(TEXT("Beyond the end is the end"), PDHaulRules::PointAt(Way, 5000.f).Equals(Way.Last(), CloseEnough));
	TestTrue(TEXT("Before the start is the start"), PDHaulRules::PointAt(Way, -10.f).Equals(Way[0], CloseEnough));

	TestEqual(TEXT("It swings no faster than allowed"), PDHaulRules::YawRateDegrees(0.f, 80.f, 0.5f, 20.f), 20.f, CloseEnough);
	TestEqual(TEXT("Stern first is in line"), PDHaulRules::YawRateDegrees(0.f, 180.f, 0.5f, 20.f), 0.f, CloseEnough);
	TestEqual(TEXT("It takes the nearer end"), PDHaulRules::YawRateDegrees(0.f, 175.f, 0.5f, 20.f), -10.f, CloseEnough);
	TestEqual(TEXT("A small turn"), PDHaulRules::YawRateDegrees(0.f, 5.f, 0.5f, 20.f), 10.f, CloseEnough);

	TestEqual(TEXT("Half the speed asks for more"),
	          PDHaulRules::StepBoost(1.f, 65.f, 130.f, 3.f, 4.f, 1.f), 2.5f, CloseEnough);
	TestEqual(TEXT("Never under what is wanted"), PDHaulRules::StepBoost(1.f, 300.f, 130.f, 3.f, 4.f, 1.f), 1.f, CloseEnough);
	TestEqual(TEXT("Never over the most"), PDHaulRules::StepBoost(3.5f, -200.f, 130.f, 3.f, 4.f, 1.f), 4.f, CloseEnough);

	const TArray<FVector> Buildings = {FVector(5000, 0, 0), FVector(-2000, 0, 0)};
	FVector Home = FVector::ZeroVector;
	TestTrue(TEXT("Headquarters first"),
	         PDHaulRules::ChooseHome(FVector::ZeroVector, FVector(0, 9000, 0), Buildings, Home)
	         && Home.Equals(FVector(0, 9000, 0), CloseEnough));
	TestTrue(TEXT("Without one the nearest building"),
	         PDHaulRules::ChooseHome(FVector::ZeroVector, TOptional<FVector>(), Buildings, Home)
	         && Home.Equals(Buildings[1], CloseEnough));
	TestFalse(TEXT("With nothing there is nowhere to go"),
	          PDHaulRules::ChooseHome(FVector::ZeroVector, TOptional<FVector>(), TArray<FVector>(), Home));
	return true;
}

#endif
