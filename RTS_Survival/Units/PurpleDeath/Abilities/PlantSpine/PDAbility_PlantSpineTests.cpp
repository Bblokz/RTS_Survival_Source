// Copyright (C) Bas Blokzijl - All rights reserved.
// Tests without a map: which targets the planted spine picks, its poses and the flight of the quill.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "PDAbility_PlantSpine.h"
#include "PDAbility_PlantSpine_Actor.h"

namespace PDAbilityPlantSpineTestsPrivate
{
	constexpr float Exact = 0.01f;
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDAbilityPlantSpineTest, "RTS.PurpleDeath.Abilities.PlantSpine",
                                 PDAbilityPlantSpineTestsPrivate::Flags)

bool FPDAbilityPlantSpineTest::RunTest(const FString& Parameters)
{
	using namespace PDAbilityPlantSpineTestsPrivate;
	const UPDAbility_PlantSpine* const Ability = GetDefault<UPDAbility_PlantSpine>();
	TestTrue(TEXT("It is the plant spine ability"), Ability->GetAbility() == EPDAbility::PlantSpine);
	TestTrue(TEXT("A place is clicked"), Ability->GetTargeting() == EPDAbilityTarget::Point);
	TestTrue(TEXT("It has a range"), Ability->GetRangeCm() > 0.f);

	// A near vehicle, a far soldier, a near soldier, one far out of range and another vehicle.
	const TArray<FPDPlantedSpineCandidate> Candidates = {
		{300.f, true}, {1500.f, false}, {500.f, false}, {100000.f, false}, {200.f, true}};
	const TArray<int32> Chosen = APDPlantedSpine::ChooseTargets(Candidates);
	TestEqual(TEXT("Three targets at most"), Chosen.Num(), 3);
	if (Chosen.Num() == 3)
	{
		TestEqual(TEXT("The nearest soldier first"), Chosen[0], 2);
		TestEqual(TEXT("Then the other soldier"), Chosen[1], 1);
		TestEqual(TEXT("Then the nearest vehicle"), Chosen[2], 4);
	}
	TestEqual(TEXT("Nothing in range, nothing chosen"),
	          APDPlantedSpine::ChooseTargets(TArray<FPDPlantedSpineCandidate>{{100000.f, false}}).Num(), 0);

	TestEqual(TEXT("It starts at the first frame"), APDPlantedSpine::GetPoseFrame(0.f, -1.f), 0.f, Exact);
	TestEqual(TEXT("A volley starts at the draw"), APDPlantedSpine::GetPoseFrame(10.f, 0.f), 168.f, Exact);
	TestTrue(TEXT("Standing it plays the idle loop"), APDPlantedSpine::GetPoseFrame(10.f, -1.f) >= 322.f);

	const FVector Start(0.f, 0.f, 700.f);
	const FVector End(2000.f, 0.f, 0.f);
	TestTrue(TEXT("The quill starts at the muzzle"),
	         UPDAbility_PlantSpine::GetFlightPlace(Start, End, 0.f).Equals(Start, Exact));
	TestTrue(TEXT("It ends on the ground"), UPDAbility_PlantSpine::GetFlightPlace(Start, End, 1.f).Equals(End, Exact));
	TestTrue(TEXT("It arcs"), UPDAbility_PlantSpine::GetFlightPlace(Start, End, 0.5f).Z > (Start.Z + End.Z) * 0.5);
	TestTrue(TEXT("A longer throw takes longer"),
	         UPDAbility_PlantSpine::GetFlightSeconds(2500.f) > UPDAbility_PlantSpine::GetFlightSeconds(1500.f));
	TestTrue(TEXT("Even a throw at its feet takes a moment"), UPDAbility_PlantSpine::GetFlightSeconds(0.f) > 0.f);
	return true;
}

#endif
