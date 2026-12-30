// Copyright (C) Bas Blokzijl - All rights reserved.
// Without a map: when the pack may be dropped, how it falls, what it costs and where a Crawler may land.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "PDAbility_HotDrop.h"

namespace PDAbilityHotDropTests
{
	constexpr float Exact = 0.01f;
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDAbilityHotDropTest, "RTS.PurpleDeath.Abilities.HotDrop",
                                 PDAbilityHotDropTests::Flags)

bool FPDAbilityHotDropTest::RunTest(const FString& Parameters)
{
	using namespace PDAbilityHotDropTests;

	TestFalse(TEXT("An empty Carrier drops nothing"), UPDAbility_HotDrop::GetMayDrop(0, true, 500.f));
	TestTrue(TEXT("A flying Carrier drops"), UPDAbility_HotDrop::GetMayDrop(6, true, 0.f));
	TestTrue(TEXT("One that hangs high drops"), UPDAbility_HotDrop::GetMayDrop(6, false, 500.f));
	TestFalse(TEXT("A landed one has its cargo order"), UPDAbility_HotDrop::GetMayDrop(6, false, 0.f));

	TestEqual(TEXT("Fall from 490 cm"), UPDAbility_HotDrop::GetFallSeconds(490.f), 1.f, Exact);
	TestTrue(TEXT("A low fall still shows"), UPDAbility_HotDrop::GetFallSeconds(0.f) > 0.f);
	TestEqual(TEXT("A higher fall is not longer without end"), UPDAbility_HotDrop::GetFallSeconds(100000.f),
	          UPDAbility_HotDrop::GetFallSeconds(50000.f), Exact);

	const FVector Start(0.f, 0.f, 400.f);
	const FVector End(100.f, 200.f, 0.f);
	TestTrue(TEXT("Starts at its claw"), UPDAbility_HotDrop::GetFallPlace(Start, End, 0.f).Equals(Start));
	TestTrue(TEXT("Ends on its place"), UPDAbility_HotDrop::GetFallPlace(Start, End, 2.f).Equals(End));
	TestTrue(TEXT("Speeds up downwards"),
	         UPDAbility_HotDrop::GetFallPlace(Start, End, 0.5f).Equals(FVector(50.f, 100.f, 300.f)));

	const float Damage = UPDAbility_HotDrop::GetDamageOfLanding(70.f);
	TestTrue(TEXT("Arrives hurt and alive"), Damage > 0.f && Damage < 70.f);

	const FVector Wanted(1000.f, 0.f, 0.f);
	const FVector Centre = FVector::ZeroVector;
	FVector Place = FVector::ZeroVector;
	const auto Anywhere = [](const FVector& At, FVector& Out)
	{
		Out = At;
		return true;
	};
	TestTrue(TEXT("Under its claw"),
	         UPDAbility_HotDrop::FindLandingPlace(Wanted, Centre, Anywhere, Place) && Place.Equals(Wanted));
	const auto OnlyNearCentre = [](const FVector& At, FVector& Out)
	{
		Out = At;
		return At.Size2D() < 10.f;
	};
	TestTrue(TEXT("Else under the Carrier"),
	         UPDAbility_HotDrop::FindLandingPlace(Wanted, Centre, OnlyNearCentre, Place) && Place.Equals(Centre));
	const auto OnlyFarOff = [](const FVector& At, FVector& Out)
	{
		Out = At;
		return At.X < -500.f;
	};
	TestTrue(TEXT("Else further round it"),
	         UPDAbility_HotDrop::FindLandingPlace(Wanted, Centre, OnlyFarOff, Place) && Place.X < -500.f);
	const auto Nowhere = [](const FVector&, FVector&) { return false; };
	TestFalse(TEXT("No ground, no drop"), UPDAbility_HotDrop::FindLandingPlace(Wanted, Centre, Nowhere, Place));
	return true;
}

#endif
