// Copyright (C) Bas Blokzijl - All rights reserved.
// Tests without a map: the sprint gives back exactly what it took, and its numbers make sense.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "PDAbility_CiliaSurge.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDUnitNumbers.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDAbilityCiliaSurgeTest, "RTS.PurpleDeath.Abilities.CiliaSurge",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FPDAbilityCiliaSurgeTest::RunTest(const FString& Parameters)
{
	using FSurge = UPDAbility_CiliaSurge;
	constexpr float Close = 0.01f;
	// Cm/s of the Burster's 34 km/h.
	constexpr float CmsPerKmh = 100000.f / 3600.f;
	const float Speed = PDUnitNumbers::Burster::MaxSpeedKmh * CmsPerKmh;

	TestTrue(TEXT("The sprint is faster"), FSurge::GetSurgeSpeed(Speed) > Speed);
	TestTrue(TEXT("An untouched speed comes back to the last bit"),
	         FSurge::GetRestoredSpeed(FSurge::GetSurgeSpeed(Speed), Speed) == Speed);
	constexpr float OtherModifier = 1.25f;
	TestEqual(TEXT("A speed raised by something else meanwhile keeps that raise"),
	          FSurge::GetRestoredSpeed(FSurge::GetSurgeSpeed(Speed) * OtherModifier, Speed), Speed * OtherModifier,
	          Close);
	TestEqual(TEXT("A speed lowered by something else meanwhile stays lowered"),
	          FSurge::GetRestoredSpeed(FSurge::GetSurgeSpeed(Speed) / OtherModifier, Speed), Speed / OtherModifier,
	          Close);

	TestTrue(TEXT("It can still turn a little"), FSurge::GetTurnShare() > 0.f);
	TestTrue(TEXT("It turns very poorly"), FSurge::GetTurnShare() <= 0.3f);
	// The drive of a Purple Death vehicle cannot go faster than its TrackForceMultiplier.
	constexpr float DriveCapCms = 3200.f;
	TestTrue(TEXT("The drive can reach the sprint speed"), FSurge::GetSurgeSpeed(Speed) < DriveCapCms);

	TestFalse(TEXT("It runs on while there is time"), FSurge::GetHasSurgeEnded(0.f, true));
	TestTrue(TEXT("It ends by its time"), FSurge::GetHasSurgeEnded(FSurge::GetSurgeSeconds(), true));
	TestTrue(TEXT("It ends when the creature cannot go on"), FSurge::GetHasSurgeEnded(0.f, false));

	const UPDAbility_CiliaSurge* const Ability = GetDefault<UPDAbility_CiliaSurge>();
	TestTrue(TEXT("It is the Cilia Surge"), Ability->GetAbility() == EPDAbility::CiliaSurge);
	TestTrue(TEXT("It happens at once"), Ability->GetTargeting() == EPDAbilityTarget::Instant);
	TestTrue(TEXT("The sprint is over before it can be used again"),
	         Ability->GetCooldownSeconds() > FSurge::GetSurgeSeconds());
	return true;
}

#endif
