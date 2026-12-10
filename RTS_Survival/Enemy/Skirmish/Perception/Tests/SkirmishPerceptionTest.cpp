// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"
#include "RTS_Survival/Enemy/Skirmish/Perception/SkirmishPerceptionRecord.h"
#include "RTS_Survival/Enemy/Skirmish/Perception/SkirmishPerceptionSettings.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace SkirmishPerceptionTests
{
	constexpr int32 Human = RTSPlayers::HumanPlayer;
	constexpr int32 OtherAI = 4;
	constexpr float Tolerance = 0.01f;

	FSkirmishPerceptionTuning MakeTuning()
	{
		FSkirmishPerceptionTuning Tuning;
		Tuning.AirAttackHalfLifeSeconds = 180.f;
		Tuning.AntiAirThresholds = {2.f, 4.5f, 8.f};
		Tuning.ArmySeenHalfLifeSeconds = 120.f;
		Tuning.AntiTankThresholds = {4.f, 8.f, 14.f};
		return Tuning;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkirmishPerceptionAirAttackTest, "RTS.Skirmish.Perception.AirAttacksRaiseAndDecay",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSkirmishPerceptionAirAttackTest::RunTest(const FString& Parameters)
{
	using namespace SkirmishPerceptionTests;
	const FSkirmishPerceptionTuning Tuning = MakeTuning();
	FSkirmishPerceptionRecord Record;
	TestEqual(TEXT("Nothing perceived: no anti-air need"), Record.GetNeedLevel(ESkirmishPerceivedNeed::AntiAir, 0., Tuning), 0);
	TestEqual(TEXT("Nothing perceived: no score"), Record.GetNeedScore(ESkirmishPerceivedNeed::AntiAir, 500., Tuning), 0.f);

	Record.AddEvidence(Human, ESkirmishPerceivedThreat::AirAttack, 1.f, 0., Tuning);
	TestEqual(TEXT("One air strike is no pattern yet"), Record.GetNeedLevel(ESkirmishPerceivedNeed::AntiAir, 0., Tuning), 0);
	Record.AddEvidence(Human, ESkirmishPerceivedThreat::AirAttack, 1.f, 0., Tuning);
	TestEqual(TEXT("Two air strikes ask for one position"), Record.GetNeedLevel(ESkirmishPerceivedNeed::AntiAir, 0., Tuning), 1);
	TestEqual(TEXT("Half the score is left after one half-life"),
	          Record.GetNeedScore(ESkirmishPerceivedNeed::AntiAir, 180., Tuning), 1.f, Tolerance);
	TestEqual(TEXT("The need is gone after one half-life without attacks"),
	          Record.GetNeedLevel(ESkirmishPerceivedNeed::AntiAir, 180., Tuning), 0);

	// Sustained strikes, one every 20 seconds.
	FSkirmishPerceptionRecord Sustained;
	for (int32 Strike = 0; Strike < 6; ++Strike)
	{
		Sustained.AddEvidence(Human, ESkirmishPerceivedThreat::AirAttack, 1.f, Strike * 20., Tuning);
	}
	TestEqual(TEXT("Six strikes in two minutes ask for two positions"),
	          Sustained.GetNeedLevel(ESkirmishPerceivedNeed::AntiAir, 100., Tuning), 2);
	for (int32 Strike = 6; Strike < 20; ++Strike)
	{
		Sustained.AddEvidence(Human, ESkirmishPerceivedThreat::AirAttack, 1.f, Strike * 20., Tuning);
	}
	TestEqual(TEXT("Air strike spam asks for every position there is a threshold for"),
	          Sustained.GetNeedLevel(ESkirmishPerceivedNeed::AntiAir, 380., Tuning), Tuning.AntiAirThresholds.Num());
	TestEqual(TEXT("Ten minutes of quiet end the need"),
	          Sustained.GetNeedLevel(ESkirmishPerceivedNeed::AntiAir, 380. + 900., Tuning), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkirmishPerceptionArmyTest, "RTS.Skirmish.Perception.ArmySightingsHoldPeak",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSkirmishPerceptionArmyTest::RunTest(const FString& Parameters)
{
	using namespace SkirmishPerceptionTests;
	const FSkirmishPerceptionTuning Tuning = MakeTuning();
	FSkirmishPerceptionRecord Record;
	// The same five tanks seen every two seconds stay five tanks: sightings do not add up.
	for (int32 Look = 0; Look < 10; ++Look)
	{
		Record.ObserveStrength(Human, ESkirmishPerceivedThreat::Armour, 5.f, Look * 2., Tuning);
	}
	TestEqual(TEXT("Repeated sightings hold the peak"), Record.GetNeedScore(ESkirmishPerceivedNeed::AntiTank, 18., Tuning), 5.f,
	          Tolerance);
	TestEqual(TEXT("Five armour points pass the first threshold"),
	          Record.GetNeedLevel(ESkirmishPerceivedNeed::AntiTank, 18., Tuning), 1);
	Record.ObserveStrength(Human, ESkirmishPerceivedThreat::Armour, 2.f, 20., Tuning);
	TestTrue(TEXT("A smaller sighting does not lower what was seen"),
	         Record.GetNeedScore(ESkirmishPerceivedNeed::AntiTank, 20., Tuning) > 4.9f);

	Record.ObserveStrength(OtherAI, ESkirmishPerceivedThreat::Armour, 4.f, 20., Tuning);
	TestEqual(TEXT("Hostile players add up"), Record.GetNeedLevel(ESkirmishPerceivedNeed::AntiTank, 20., Tuning), 2);
	TestEqual(TEXT("Each player keeps its own score"),
	          Record.GetThreatScoreOfPlayer(OtherAI, ESkirmishPerceivedThreat::Armour, 20., Tuning), 4.f, Tolerance);
	Record.KeepOnlyPlayers(FRTSPlayers::GetPlayerBit(Human));
	TestEqual(TEXT("A player that is no longer hostile is forgotten"),
	          Record.GetThreatScoreOfPlayer(OtherAI, ESkirmishPerceivedThreat::Armour, 20., Tuning), 0.f);
	TestEqual(TEXT("Armour tells nothing about aircraft"), Record.GetNeedLevel(ESkirmishPerceivedNeed::AntiAir, 20., Tuning), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkirmishPerceptionThresholdTest, "RTS.Skirmish.Perception.Thresholds",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSkirmishPerceptionThresholdTest::RunTest(const FString& Parameters)
{
	const TArray<float> Thresholds = {2.f, 4.5f, 8.f};
	TestEqual(TEXT("Below the first"), FSkirmishPerceptionRecord::CountThresholdsReached(Thresholds, 1.99f), 0);
	TestEqual(TEXT("On the first"), FSkirmishPerceptionRecord::CountThresholdsReached(Thresholds, 2.f), 1);
	TestEqual(TEXT("Between"), FSkirmishPerceptionRecord::CountThresholdsReached(Thresholds, 5.f), 2);
	TestEqual(TEXT("Past the last"), FSkirmishPerceptionRecord::CountThresholdsReached(Thresholds, 100.f), 3);
	TestEqual(TEXT("No thresholds, no need"), FSkirmishPerceptionRecord::CountThresholdsReached({}, 100.f), 0);
	TestEqual(TEXT("A zero threshold is never reached by no evidence"),
	          FSkirmishPerceptionRecord::CountThresholdsReached({0.f}, 0.f), 0);

	const FSkirmishPerceptionTuning Defaults;
	TestTrue(TEXT("The defaults ask for at least one anti-air position"), Defaults.AntiAirThresholds.Num() >= 1);
	for (int32 Index = 1; Index < Defaults.AntiAirThresholds.Num(); ++Index)
	{
		TestTrue(TEXT("Anti-air thresholds climb"), Defaults.AntiAirThresholds[Index] > Defaults.AntiAirThresholds[Index - 1]);
	}
	TestTrue(TEXT("One air strike alone does not start a building"),
	         Defaults.AirStrikeAbilityEvidence < Defaults.AntiAirThresholds[0]);
	return true;
}

#endif
