// Copyright (C) Bas Blokzijl - All rights reserved.
// Tests without a map: when a patch is laid, how it rises and withers, and where it counts.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "PDAbility_LayArtery.h"
#include "RTS_Survival/Units/PurpleDeath/Worms/PDWormNumbers.h"

namespace PDAbilityLayArteryTestsPrivate
{
	constexpr float Exact = 0.01f;
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDAbilityLayArteryTest, "RTS.PurpleDeath.Abilities.LayArtery",
                                 PDAbilityLayArteryTestsPrivate::Flags)

bool FPDAbilityLayArteryTest::RunTest(const FString& Parameters)
{
	using namespace PDAbilityLayArteryTestsPrivate;
	namespace Rules = PDAbilityLayArteryRules;

	const UPDAbility_LayArtery* const Ability = GetDefault<UPDAbility_LayArtery>();
	TestTrue(TEXT("its own ability"), Ability->GetAbility() == EPDAbility::LayArtery);
	TestTrue(TEXT("a toggle"), Ability->GetTargeting() == EPDAbilityTarget::Toggle);
	TestEqual(TEXT("no cooldown on a toggle"), Ability->GetCooldownSeconds(), 0);
	TestTrue(TEXT("it moves slower, but moves"), Rules::GetSpeedShare() > 0.f && Rules::GetSpeedShare() < 1.f);

	const TOptional<FVector> None;
	const TOptional<FVector> Origin = FVector::ZeroVector;
	TestTrue(TEXT("first patch at once"), Rules::GetShouldLayPoint(None, FVector::ZeroVector));
	TestFalse(TEXT("none while it stands"), Rules::GetShouldLayPoint(Origin, FVector::ZeroVector));
	TestFalse(TEXT("height alone is no way"), Rules::GetShouldLayPoint(Origin, FVector(0.f, 0.f, 1000.f)));
	TestTrue(TEXT("one after it has moved on"), Rules::GetShouldLayPoint(Origin, FVector(350.f, 0.f, 0.f)));

	// At full speed, not slowed, the patches of one drive still make one strand.
	constexpr float CmPerSecondOfKmh = 100000.f / 3600.f;
	const float LongestStep = 300.f + PDWormNumbers::RootRunner::MaxSpeedKmh * CmPerSecondOfKmh * Rules::GetLaySeconds();
	TestTrue(TEXT("a driving worm leaves one strand"),
	         Rules::GetShouldJoin(FVector::ZeroVector, FVector(LongestStep, 0.f, 0.f)));
	TestFalse(TEXT("a jump breaks it"), Rules::GetShouldJoin(FVector::ZeroVector, FVector(3000.f, 0.f, 0.f)));

	const float Life = Rules::GetLifeSeconds();
	TestEqual(TEXT("starts under ground"), Rules::GetSunkShare(0.f), 1.f, Exact);
	TestEqual(TEXT("fully up in its life"), Rules::GetSunkShare(Life * 0.5f), 0.f, Exact);
	TestEqual(TEXT("gone under at the end"), Rules::GetSunkShare(Life), 1.f, Exact);
	TestEqual(TEXT("half sunk"), Rules::GetSunkShare(Life - Rules::GetSinkSeconds() * 0.5f), 0.5f, Exact);
	TestFalse(TEXT("lives until then"), Rules::GetIsWithered(Life - 0.1f));
	TestTrue(TEXT("withers"), Rules::GetIsWithered(Life));

	const float Radius = Rules::GetPatchRadiusCm();
	TestTrue(TEXT("on the patch"), Rules::GetIsInPatch(FVector::ZeroVector, FVector(Radius - 1.f, 0.f, 50.f)));
	TestFalse(TEXT("beside it"), Rules::GetIsInPatch(FVector::ZeroVector, FVector(0.f, Radius + 1.f, 0.f)));
	TestFalse(TEXT("on a bridge above it"), Rules::GetIsInPatch(FVector::ZeroVector, FVector(0.f, 0.f, 600.f)));

	TestEqual(TEXT("short trail keeps all"), Rules::GetNumToDrop(10), 0);
	TestEqual(TEXT("long trail drops the oldest"), Rules::GetNumToDrop(100), 100 - 64);
	return true;
}

#endif
