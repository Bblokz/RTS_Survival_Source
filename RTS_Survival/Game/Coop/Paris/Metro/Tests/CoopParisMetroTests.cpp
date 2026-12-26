// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "RTS_Survival/Game/Coop/Paris/Metro/CoopParisMetro.h"

namespace CoopParisMetroTestsPrivate
{
	constexpr auto Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr int32 NeededMs = 20000;
	constexpr int64 LookMs = 250;

	const FCoopParisMetroSight Nobody{false, false, false};
	const FCoopParisMetroSight Near{true, false, false};
	const FCoopParisMetroSight AtDoor{true, true, false};
	const FCoopParisMetroSight Fight{true, true, true};
	const FCoopParisMetroSight EnemyOnly{false, false, true};

	/** @return How often the squads were freed in this time. */
	int32 Run(FCoopParisMetro& Metro, const FCoopParisMetroSight& Sight, const int64 TotalMs)
	{
		int32 Freed = 0;
		for (int64 Passed = 0; Passed < TotalMs; Passed += LookMs)
		{
			Freed += Metro.Advance(Sight, LookMs, NeededMs, false) ? 1 : 0;
		}
		return Freed;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopParisMetroHoldTest, "RTS.Coop.Paris.Metro.Hold",
	CoopParisMetroTestsPrivate::Flags)

bool FCoopParisMetroHoldTest::RunTest(const FString&)
{
	using namespace CoopParisMetroTestsPrivate;
	FCoopParisMetro Metro;
	(void)Run(Metro, Nobody, 1000);
	(void)Run(Metro, EnemyOnly, 1000);
	TestTrue(TEXT("Nobody has found it"), Metro.GetState() == ECoopParisMetroState::Unknown);
	(void)Run(Metro, Near, 1000);
	TestTrue(TEXT("Found"), Metro.GetState() == ECoopParisMetroState::Found && Metro.GetHeldMs() == 0);
	TestEqual(TEXT("Not yet"), Run(Metro, AtDoor, NeededMs - LookMs), 0);
	TestTrue(TEXT("Opening"), Metro.GetState() == ECoopParisMetroState::Opening);
	TestEqual(TEXT("Freed once"), Run(Metro, AtDoor, 5000), 1);
	TestTrue(TEXT("Stays freed"), Metro.GetState() == ECoopParisMetroState::Freed);
	TestFalse(TEXT("Too late to lose it"), Metro.Advance(AtDoor, LookMs, NeededMs, true));
	TestTrue(TEXT("Still freed"), Metro.GetState() == ECoopParisMetroState::Freed);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopParisMetroBlockTest, "RTS.Coop.Paris.Metro.Block",
	CoopParisMetroTestsPrivate::Flags)

bool FCoopParisMetroBlockTest::RunTest(const FString&)
{
	using namespace CoopParisMetroTestsPrivate;
	FCoopParisMetro Metro;
	(void)Run(Metro, AtDoor, 10000);
	(void)Run(Metro, Fight, 5000);
	TestTrue(TEXT("Enemies block the door"), Metro.GetState() == ECoopParisMetroState::Blocked);
	TestEqual(TEXT("but take no time away"), Metro.GetHeldMs(), 10000);
	(void)Run(Metro, Nobody, 6000);
	TestTrue(TEXT("Nobody at the door"), Metro.GetState() == ECoopParisMetroState::Found);
	TestTrue(TEXT("The time runs back slowly"), Metro.GetHeldMs() < 10000 && Metro.GetHeldMs() > 6000);
	(void)Run(Metro, Nobody, 60000);
	TestEqual(TEXT("not below zero"), Metro.GetHeldMs(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopParisMetroLostTest, "RTS.Coop.Paris.Metro.Lost",
	CoopParisMetroTestsPrivate::Flags)

bool FCoopParisMetroLostTest::RunTest(const FString&)
{
	using namespace CoopParisMetroTestsPrivate;
	FCoopParisMetro Metro;
	(void)Run(Metro, AtDoor, NeededMs - LookMs);
	TestFalse(TEXT("The growth comes first"), Metro.Advance(AtDoor, LookMs, NeededMs, true));
	TestTrue(TEXT("Lost"), Metro.GetState() == ECoopParisMetroState::Lost);
	TestEqual(TEXT("Lost for good"), Run(Metro, AtDoor, NeededMs * 2), 0);
	TestFalse(TEXT("Nobody came out"), Metro.GetHasLivingBurrowers());
	return true;
}

#endif
