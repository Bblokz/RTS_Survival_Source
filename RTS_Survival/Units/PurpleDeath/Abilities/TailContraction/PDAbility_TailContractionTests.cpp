// Copyright (C) Bas Blokzijl - All rights reserved.
// Tests without a map: where the Latcher may be thrown and how hard the punch is.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "PDAbility_TailContraction.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDUnitNumbers.h"

namespace PDAbilityTailContractionTestsPrivate
{
	constexpr float Exact = 0.01f;
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDAbilityTailContractionTest, "RTS.PurpleDeath.Abilities.TailContraction",
                                 PDAbilityTailContractionTestsPrivate::Flags)

bool FPDAbilityTailContractionTest::RunTest(const FString& Parameters)
{
	using namespace PDAbilityTailContractionTestsPrivate;
	namespace Rules = PDAbilityTailContractionRules;

	const FVector Preferred(0.f, -3.f, 2.f);
	const TArray<FVector> Directions = Rules::GetThrowDirections(Preferred);
	TestEqual(TEXT("eight ways to be thrown"), Directions.Num(), 8);
	TestTrue(TEXT("the preferred way first, flat"), Directions[0].Equals(FVector(0.f, -1.f, 0.f), Exact));
	TestTrue(TEXT("straight towards it last"), Directions.Last().Equals(FVector(0.f, 1.f, 0.f), Exact));
	for (int32 Index = 0; Index < Directions.Num(); ++Index)
	{
		TestTrue(TEXT("a flat unit direction"), Directions[Index].IsUnit() && FMath::IsNearlyZero(Directions[Index].Z));
		for (int32 Other = Index + 1; Other < Directions.Num(); ++Other)
		{
			TestFalse(TEXT("every way only once"), Directions[Index].Equals(Directions[Other], Exact));
		}
	}
	TestTrue(TEXT("without a preference it still has a first way"),
	         Rules::GetThrowDirections(FVector::ZeroVector)[0].IsUnit());

	const float Nearest = Rules::GetThrowDistanceCm(0.f, 0.f);
	const float Furthest = Rules::GetThrowDistanceCm(5000.f, 300.f);
	TestTrue(TEXT("always thrown clear"), Nearest > 0.f && Furthest >= Nearest);
	TestEqual(TEXT("but not thrown for ever"), Rules::GetThrowDistanceCm(9000.f, 300.f), Furthest, Exact);
	TestTrue(TEXT("thrown well past the hulls of a medium tank and itself"),
	         Rules::GetThrowDistanceCm(350.f, 290.f) >= 350.f + 290.f + 300.f);

	using namespace PDUnitNumbers;
	TestTrue(TEXT("The punch is worth more than four seconds of the sting"),
	         Rules::GetPunchDamage() > Latcher::RoofDamagePerSecond * Latcher::SecondsBetweenLeaps);
	TestTrue(TEXT("and less than a Burster, which dies of it"), Rules::GetPunchDamage() < Burster::DirectDamage);

	const UPDAbility_TailContraction* const Ability = GetDefault<UPDAbility_TailContraction>();
	TestTrue(TEXT("Its kind"), Ability->GetAbility() == EPDAbility::TailContraction);
	TestTrue(TEXT("Happens at once"), Ability->GetTargeting() == EPDAbilityTarget::Instant);
	TestFalse(TEXT("Not without a vehicle under it"), Ability->CanActivate(FVector::ZeroVector, nullptr));
	return true;
}

#endif
