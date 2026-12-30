// Copyright (C) Bas Blokzijl - All rights reserved.
// Tests without a map: where the hatch pod may come down, how it flies and how weak its Crawlers are.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "PDAbility_HatchPod.h"
#include "PDAbility_HatchPodParts.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDUnitNumbers.h"

namespace PDAbilityHatchPodTestsPrivate
{
	constexpr float Exact = 0.1f;
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDAbilityHatchPodTest, "RTS.PurpleDeath.Abilities.HatchPod",
                                 PDAbilityHatchPodTestsPrivate::Flags)

bool FPDAbilityHatchPodTest::RunTest(const FString& Parameters)
{
	using namespace PDAbilityHatchPodTestsPrivate;
	const UPDAbility_HatchPod* const Ability = GetDefault<UPDAbility_HatchPod>();
	TestTrue(TEXT("It is the hatch pod, aimed at a place"),
	         Ability->GetAbility() == EPDAbility::HatchPod && Ability->GetTargeting() == EPDAbilityTarget::Point);
	TestTrue(TEXT("A Bloom never has two packs out"),
	         Ability->GetCooldownSeconds() > UPDHatchedPackComponent::GetLifeSeconds());

	TestFalse(TEXT("Near places cannot be lobbed at"),
	          UPDAbility_HatchPod::GetIsFarEnough(FVector::ZeroVector, FVector(900.f, 0.f, 0.f), 1000.f));
	TestTrue(TEXT("Height does not count for the dead ground"),
	         not UPDAbility_HatchPod::GetIsFarEnough(FVector::ZeroVector, FVector(900.f, 0.f, 5000.f), 1000.f)
	         && UPDAbility_HatchPod::GetIsFarEnough(FVector::ZeroVector, FVector(1100.f, 0.f, 0.f), 1000.f));

	const auto Everywhere = [](const FVector& Place) -> TOptional<FVector> { return Place; };
	const TOptional<FVector> Open = UPDAbility_HatchPod::ChooseLanding(FVector(10.f, 20.f, 0.f), 300.f, Everywhere);
	TestTrue(TEXT("On open ground it lands where clicked"), Open.IsSet() && Open->Equals(FVector(10.f, 20.f, 0.f)));
	const auto WestOnly = [](const FVector& Place) -> TOptional<FVector>
	{
		return Place.X <= 0.f ? TOptional<FVector>(Place) : TOptional<FVector>();
	};
	const TOptional<FVector> Edge = UPDAbility_HatchPod::ChooseLanding(FVector::ZeroVector, 300.f, WestOnly);
	TestTrue(TEXT("It moves so that both Crawlers have ground"), Edge.IsSet() && Edge->X <= -300.f + Exact);
	const auto Nowhere = [](const FVector&) -> TOptional<FVector> { return {}; };
	TestFalse(TEXT("No ground, no landing"),
	          UPDAbility_HatchPod::ChooseLanding(FVector::ZeroVector, 300.f, Nowhere).IsSet());

	const FVector From(0.f, 0.f, 200.f);
	const FVector To(4000.f, 0.f, 0.f);
	TestTrue(TEXT("The arc starts at the muzzle and ends on the ground"),
	         APDHatchPod::GetArcPlace(From, To, 1000.f, 0.f).Equals(From, Exact)
	         && APDHatchPod::GetArcPlace(From, To, 1000.f, 1.3f).Equals(To, Exact));
	TestEqual(TEXT("Height half way"),
	          static_cast<float>(APDHatchPod::GetArcPlace(From, To, 1000.f, 0.5f).Z), 1100.f, Exact);
	TestTrue(TEXT("A longer throw flies longer and higher"),
	         APDHatchPod::GetFlightSeconds(7000.f) > APDHatchPod::GetFlightSeconds(4000.f)
	         && APDHatchPod::GetApexCm(7000.f) > APDHatchPod::GetApexCm(4000.f));

	const float Health = UPDHatchedPackComponent::GetWeakHealth(PDUnitNumbers::Crawler::MaxHealth);
	const float Sting = UPDHatchedPackComponent::GetWeakStingDamage(PDUnitNumbers::Crawler::StingDamage);
	TestTrue(TEXT("The hatched Crawlers are weaker than trained ones"),
	         Health > 0.f && Health < PDUnitNumbers::Crawler::MaxHealth
	         && Sting > 0.f && Sting < PDUnitNumbers::Crawler::StingDamage);
	return true;
}

#endif
