// Copyright (C) Bas Blokzijl - All rights reserved.
// Undermine without a map: what it may target, how hard it hits, and that the burrow plan obeys its hold.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "PDAbility_Undermine.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansionEnums.h"
#include "RTS_Survival/Units/PurpleDeath/Worms/PDBurrowPlan.h"
#include "RTS_Survival/Units/PurpleDeath/Worms/PDWormNumbers.h"

namespace PDAbilityUndermineTestPrivate
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;
	// A little past a phase, so rounding does not matter.
	constexpr float Past = 0.1f;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDAbilityUndermineTest, "RTS.PurpleDeath.Abilities.Undermine",
                                 PDAbilityUndermineTestPrivate::Flags)

bool FPDAbilityUndermineTest::RunTest(const FString& Parameters)
{
	using namespace PDAbilityUndermineTestPrivate;
	using EType = EBuildingExpansionType;

	TestTrue(TEXT("A Pak pit is a target"), FPDUndermineRules::GetIsDefensiveExpansion(EType::BTX_GerPak40Pit, true));
	TestTrue(TEXT("A bunker is a target, also with no gun left"),
	         FPDUndermineRules::GetIsDefensiveExpansion(EType::BTX_RusMegaBunker, false));
	TestTrue(TEXT("An armed expansion that no list names is a target"),
	         FPDUndermineRules::GetIsDefensiveExpansion(EType::BTX_RusAssemblyYard, true));
	TestFalse(TEXT("A store is none"), FPDUndermineRules::GetIsDefensiveExpansion(EType::BTX_RusAmmoStorage, false));
	TestFalse(TEXT("A wall is none"), FPDUndermineRules::GetIsDefensiveExpansion(EType::BTX_RusWall, false));
	TestFalse(TEXT("A nest on a roof is none"),
	          FPDUndermineRules::GetIsDefensiveExpansion(EType::BTX_GerCommMG42Nests, true));

	TestTrue(TEXT("Stronger structures take more"),
	         FPDUndermineRules::GetDamage(4000.f) > FPDUndermineRules::GetDamage(800.f));
	TestTrue(TEXT("But not all of a heavy bunker"), FPDUndermineRules::GetDamage(4000.f) < 4000.f * 0.6f);
	TestTrue(TEXT("It is under before it comes up"),
	         FPDUndermineRules::GetTunnelSeconds() > PDWormNumbers::Burrower::DiveSeconds);
	TestTrue(TEXT("It is still out when the damage lands"),
	         FPDUndermineRules::GetExposedSeconds() > FPDUndermineRules::GetStrikeDelaySeconds());

	FPDBurrowPlan Plan;
	FPDBurrowLook Look;
	// Nothing that would let it come up by itself, and an order that would send it down.
	Look.bMustGo = true;
	Look.Hold = EPDBurrowHold::Out;
	TestTrue(TEXT("Held out it rises"), Plan.Update(Look, Past) == EPDBurrowPhase::Rises);
	TestTrue(TEXT("and comes up"),
	         Plan.Update(Look, PDWormNumbers::Burrower::RiseSeconds + Past) == EPDBurrowPhase::Up);
	TestTrue(TEXT("and cannot dive"), Plan.Update(Look, 30.f) == EPDBurrowPhase::Up);
	Look.Hold = EPDBurrowHold::Under;
	TestTrue(TEXT("Held under it dives"), Plan.Update(Look, Past) == EPDBurrowPhase::Dives);
	TestTrue(TEXT("to below"),
	         Plan.Update(Look, PDWormNumbers::Burrower::DiveSeconds + Past) == EPDBurrowPhase::Below);
	Look.bMustGo = false;
	Look.bHasPrey = true;
	Look.bIsFreeAbove = true;
	Look.SecondsStill = 10.f;
	TestTrue(TEXT("and stays there beside prey"), Plan.Update(Look, Past) == EPDBurrowPhase::Below);
	Look.Hold = EPDBurrowHold::None;
	TestTrue(TEXT("Free again it comes up"), Plan.Update(Look, Past) == EPDBurrowPhase::Rises);
	return true;
}

#endif
