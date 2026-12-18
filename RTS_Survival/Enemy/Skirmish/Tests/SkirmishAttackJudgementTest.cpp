// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishAttackJudgement.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishPersonality.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishPersonalitySettings.h"
#include "RTS_Survival/Game/Difficulty/GameDifficulty.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace SkirmishAttackJudgementTest
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr float ValueTolerance = 0.01f;

	FSkirmishJudgementRule BalancedNormal()
	{
		return SkirmishAttackJudgement::ResolveRule(ESkirmishPersonality::Balanced, false, nullptr,
		                                            ERTSGameDifficulty::Normal, true);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkirmishJudgementRuleTest, "RTS.Skirmish.Judgement.Rules",
	SkirmishAttackJudgementTest::Flags)

bool FSkirmishJudgementRuleTest::RunTest(const FString& Parameters)
{
	using namespace SkirmishAttackJudgement;
	TestFalse(TEXT("New To RTS keeps the old waves"),
		ResolveRule(ESkirmishPersonality::Aggressive, false, nullptr, ERTSGameDifficulty::NewToRTS, true).bEnabled);
	TestFalse(TEXT("Placed controllers keep the old waves"),
		ResolveRule(ESkirmishPersonality::Aggressive, false, nullptr, ERTSGameDifficulty::Hard, false).bEnabled);
	const FSkirmishJudgementRule Turtle = ResolveRule(ESkirmishPersonality::Aggressive, true, nullptr,
	                                                  ERTSGameDifficulty::Normal, true);
	const FSkirmishJudgementRule Defensive = GetPersonalityRule(ESkirmishPersonality::Defensive);
	TestTrue(TEXT("Turtle judges like a Defensive side"),
		Turtle.bEnabled && FMath::IsNearlyEqual(Turtle.RequiredStrengthRatio, Defensive.RequiredStrengthRatio));
	TestEqual(TEXT("Turtle never raids"), Turtle.RaidChance, 0.f);
	TestEqual(TEXT("Steamroller never raids"), GetPersonalityRule(ESkirmishPersonality::Steamroller).RaidChance, 0.f);
	TestTrue(TEXT("Aggressive goes with less strength than Defensive"),
		GetPersonalityRule(ESkirmishPersonality::Aggressive).RequiredStrengthRatio < Defensive.RequiredStrengthRatio);

	FSkirmishAttackStyle HarvesterHunters;
	HarvesterHunters.bOverrideRaids = true;
	HarvesterHunters.RaidChance = 0.8f;
	TestEqual(TEXT("An option sets its own raid chance"),
		ResolveRule(ESkirmishPersonality::Aggressive, false, &HarvesterHunters, ERTSGameDifficulty::Normal, true).RaidChance,
		0.8f);
	TestEqual(TEXT("New To RTS never raids, whatever the option"),
		ResolveRule(ESkirmishPersonality::Aggressive, false, &HarvesterHunters, ERTSGameDifficulty::NewToRTS, true).RaidChance,
		0.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkirmishJudgementValueTest, "RTS.Skirmish.Judgement.Values",
	SkirmishAttackJudgementTest::Flags)

bool FSkirmishJudgementValueTest::RunTest(const FString& Parameters)
{
	using namespace SkirmishAttackJudgement;
	const float Heavy = GetTankValue(ETankSubtype::Tank_KingTiger);
	const float Medium = GetTankValue(ETankSubtype::Tank_PzIV_G);
	const float Light = GetTankValue(ETankSubtype::Tank_T70);
	TestTrue(TEXT("Heavy > medium > light"), Heavy > Medium && Medium > Light);
	TestTrue(TEXT("A Panzerjaeger counts as a tank destroyer, not a light tank"),
		FMath::IsNearlyEqual(GetTankValue(ETankSubtype::Tank_PzJager), Medium));
	TestTrue(TEXT("A towed howitzer counts less than an infantry squad"),
		GetSquadValue(ESquadSubtype::Squad_Rus_ML20_152mm) < GetSquadValue(ESquadSubtype::Squad_Rus_HazmatEngineers));
	TestEqual(TEXT("Full health keeps the whole value"), ScaleByHealth(Medium, 1.f), Medium, SkirmishAttackJudgementTest::ValueTolerance);
	TestEqual(TEXT("A wreck at no health still counts a quarter"), ScaleByHealth(Medium, 0.f), Medium * 0.25f,
		SkirmishAttackJudgementTest::ValueTolerance);
	TestEqual(TEXT("A structure without weapons is no defence"), GetDefenseValue(0), 0.f);
	TestEqual(TEXT("Defence value stops growing at three weapons"), GetDefenseValue(5), GetDefenseValue(3));
	TestTrue(TEXT("Light tanks and armoured cars raid"), GetIsRaidVehicle(ETankSubtype::Tank_T70)
		&& GetIsRaidVehicle(ETankSubtype::Tank_Sdkfz250));
	TestFalse(TEXT("Medium tanks do not raid"), GetIsRaidVehicle(ETankSubtype::Tank_T34_85));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkirmishJudgementWaveTest, "RTS.Skirmish.Judgement.Waves",
	SkirmishAttackJudgementTest::Flags)

bool FSkirmishJudgementWaveTest::RunTest(const FString& Parameters)
{
	using namespace SkirmishAttackJudgement;
	const FSkirmishJudgementRule Rule = SkirmishAttackJudgementTest::BalancedNormal();
	const FSkirmishWaveJudgement Unknown = JudgeWave(6.f, 4, 0.f, 0.0, Rule);
	TestTrue(TEXT("Nothing known at the target: go with the normal group"),
		Unknown.Verdict == ESkirmishWaveVerdict::Go && Unknown.UnitsNeeded == 0);

	// Four defenders of strength 2 need 8.8 at Balanced's 1.1; ten units of 1.5 bring 15.
	const float Required = GetRequiredValue(8.f, 0.f, Rule);
	TestEqual(TEXT("Required strength is the known enemy times the ratio"), Required, 8.8f, SkirmishAttackJudgementTest::ValueTolerance);
	const FSkirmishWaveJudgement Strong = JudgeWave(15.f, 10, Required, 0.0, Rule);
	TestTrue(TEXT("A strong pool goes with as many units as bring the strength"),
		Strong.Verdict == ESkirmishWaveVerdict::Go && Strong.UnitsNeeded == 6);

	const FSkirmishWaveJudgement Weak = JudgeWave(5.f, 4, Required, Rule.MaxHoldSeconds - 1.0, Rule);
	TestTrue(TEXT("A weak pool waits"), Weak.Verdict == ESkirmishWaveVerdict::Hold);
	const FSkirmishWaveJudgement Waited = JudgeWave(5.f, 4, Required, Rule.MaxHoldSeconds, Rule);
	TestTrue(TEXT("After the longest hold it goes with every free unit"),
		Waited.Verdict == ESkirmishWaveVerdict::GoAfterHold && Waited.UnitsNeeded == 4);

	const FSkirmishWaveJudgement Disabled = JudgeWave(1.f, 1, 100.f, 0.0, FSkirmishJudgementRule());
	TestTrue(TEXT("A side that does not judge always goes"), Disabled.Verdict == ESkirmishWaveVerdict::Go);

	TestEqual(TEXT("A target that beat a wave needs more than that wave next time"),
		GetRequiredValue(0.f, 10.f, Rule), 10.f * RepelledMargin, SkirmishAttackJudgementTest::ValueTolerance);
	TestEqual(TEXT("A beaten wave is half remembered after one half-life"),
		GetDecayedRepelledValue(10.f, RepelledHalfLifeSeconds), 5.f, SkirmishAttackJudgementTest::ValueTolerance);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkirmishJudgementRetreatTest, "RTS.Skirmish.Judgement.Retreat",
	SkirmishAttackJudgementTest::Flags)

bool FSkirmishJudgementRetreatTest::RunTest(const FString& Parameters)
{
	using namespace SkirmishAttackJudgement;
	const FSkirmishJudgementRule Rule = SkirmishAttackJudgementTest::BalancedNormal();
	const auto Reason = [&Rule](const float Start, const float Current, const float Enemy)
	{
		return GetRetreatReason(Start, Current, Enemy, Rule.RetreatKeepFraction, Rule.OutmatchRatio);
	};
	TestTrue(TEXT("No enemy known near the wave: it carries on"), Reason(10.f, 2.f, 0.f) == ESkirmishRetreatReason::None);
	TestTrue(TEXT("A far stronger enemy sends it home at once"),
		Reason(10.f, 10.f, 25.f) == ESkirmishRetreatReason::Outmatched);
	TestTrue(TEXT("Heavy losses against a stronger enemy send it home"),
		Reason(10.f, 4.f, 6.f) == ESkirmishRetreatReason::Losses);
	TestTrue(TEXT("Heavy losses against a weaker enemy: it finishes the fight"),
		Reason(10.f, 4.f, 3.f) == ESkirmishRetreatReason::None);
	TestTrue(TEXT("Light losses against an even enemy: it fights on"),
		Reason(10.f, 8.f, 9.f) == ESkirmishRetreatReason::None);
	TestTrue(TEXT("A raid gives up at an even fight"),
		GetRetreatReason(3.f, 3.f, 3.f, RaidKeepFraction, RaidOutmatchRatio) == ESkirmishRetreatReason::Outmatched);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkirmishJudgementRaidTest, "RTS.Skirmish.Judgement.RaidSparing",
	SkirmishAttackJudgementTest::Flags)

bool FSkirmishJudgementRaidTest::RunTest(const FString& Parameters)
{
	using namespace SkirmishAttackJudgement;
	TestTrue(TEXT("Eight free units: two raiders leave the main wave its four"), GetCanSpareRaid(8, 12.f, 2, 2.f, 4, 8.f));
	TestFalse(TEXT("The main wave would lose its group size"), GetCanSpareRaid(5, 12.f, 2, 2.f, 4, 0.f));
	TestFalse(TEXT("The main wave would lose the strength its target needs"), GetCanSpareRaid(8, 9.f, 2, 2.f, 4, 8.f));
	TestFalse(TEXT("One vehicle is no raid"), GetCanSpareRaid(8, 12.f, 1, 1.f, 4, 0.f));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkirmishJudgementRaidTrainingTest, "RTS.Skirmish.Judgement.RaidTraining",
	SkirmishAttackJudgementTest::Flags)

bool FSkirmishJudgementRaidTrainingTest::RunTest(const FString& Parameters)
{
	using namespace SkirmishAttackJudgement;
	const float Aggressive = GetRaidTrainingShare(GetPersonalityRule(ESkirmishPersonality::Aggressive).RaidChance, 0);
	const float Defensive = GetRaidTrainingShare(GetPersonalityRule(ESkirmishPersonality::Defensive).RaidChance, 0);
	TestTrue(TEXT("A side that raids more trains more light tanks"), Aggressive > Defensive && Defensive > 0.f);
	TestEqual(TEXT("Steamroller never raids, so no extra light tanks"),
		GetRaidTrainingShare(GetPersonalityRule(ESkirmishPersonality::Steamroller).RaidChance, 0), 0.f);
	TestEqual(TEXT("A standing raid detachment needs no more"),
		GetRaidTrainingShare(1.f, RaidDetachmentVehicles), 0.f);
	TestTrue(TEXT("One light vehicle short still trains"), GetRaidTrainingShare(1.f, RaidDetachmentVehicles - 1) > 0.f);
	TestTrue(TEXT("Light tanks never take over the training"), GetRaidTrainingShare(1.f, 0) < 0.5f);
	// The bucket values of the React run: a fixed top-up of 1.9 to a light bucket of 35 added nothing.
	const float TopUp = GetTopUpForShare(35.f, 400.f, 0.3f);
	TestTrue(TEXT("The top-up brings the bucket to its share"), FMath::IsNearlyEqual((35.f + TopUp) / (400.f + TopUp), 0.3f, 0.001f));
	TestEqual(TEXT("A bucket above its share gets nothing"), GetTopUpForShare(200.f, 400.f, 0.3f), 0.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkirmishJudgementHeldUnitsTest, "RTS.Skirmish.Judgement.HeldUnits",
	SkirmishAttackJudgementTest::Flags)

bool FSkirmishJudgementHeldUnitsTest::RunTest(const FString& Parameters)
{
	using namespace SkirmishAttackJudgement;
	TestEqual(TEXT("An empty reserve wants one full raid"), GetRaidReserveShortfall(true, 0), RaidMaxUnits);
	TestEqual(TEXT("A full reserve wants nothing"), GetRaidReserveShortfall(true, RaidReserveVehicles), 0);
	TestEqual(TEXT("A side that does not raid keeps no reserve"), GetRaidReserveShortfall(false, 0), 0);
	TestTrue(TEXT("The reserve trains within the raid detachment"), RaidReserveVehicles < RaidDetachmentVehicles);
	TestTrue(TEXT("A half-dead tank stops at the repair post"), GetShouldStopForRepair(0.5f));
	TestFalse(TEXT("A scratched tank does not"), GetShouldStopForRepair(0.9f));
	return true;
}

#endif
