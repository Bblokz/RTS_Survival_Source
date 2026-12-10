// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"
#include "RTS_Survival/Enemy/Skirmish/Difficulty/SkirmishDifficultyBonusComponent.h"
#include "RTS_Survival/Enemy/Skirmish/Difficulty/SkirmishDifficultyBonusSettings.h"
#include "RTS_Survival/Enemy/StrategicAI/Component/EnemyStrategicAIComponent.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkirmishDifficultyBonusDefaultsTest,
	"RTS.Skirmish.Difficulty.DefaultsClimb",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSkirmishDifficultyBonusDefaultsTest::RunTest(const FString& Parameters)
{
	const USkirmishDifficultyBonusSettings* const Settings = GetDefault<USkirmishDifficultyBonusSettings>();
	const FSkirmishDifficultyBonus& NewToRTS = Settings->GetForDifficulty(ERTSGameDifficulty::NewToRTS);
	TestEqual(TEXT("New To RTS has no income bonus"), NewToRTS.HarvestIncomeMultiplier, 1.f);
	TestEqual(TEXT("New To RTS keeps the attack tempo"), NewToRTS.AttackCooldownMultiplier, 1.f);
	TestEqual(TEXT("New To RTS gives no veterancy"), NewToRTS.StartingVeterancyRanks, 0);

	const ERTSGameDifficulty Order[] = {
		ERTSGameDifficulty::NewToRTS, ERTSGameDifficulty::Normal, ERTSGameDifficulty::Hard,
		ERTSGameDifficulty::Brutal, ERTSGameDifficulty::Ironman
	};
	constexpr int32 DifficultyCount = UE_ARRAY_COUNT(Order);
	for (int32 Index = 1; Index < DifficultyCount; ++Index)
	{
		const FSkirmishDifficultyBonus& Easier = Settings->GetForDifficulty(Order[Index - 1]);
		const FSkirmishDifficultyBonus& Harder = Settings->GetForDifficulty(Order[Index]);
		const FString Step = FString::Printf(TEXT(" (step %d)"), Index);
		TestTrue(TEXT("Harvest income climbs") + Step, Harder.HarvestIncomeMultiplier > Easier.HarvestIncomeMultiplier);
		TestTrue(TEXT("Passive income climbs") + Step, Harder.PassiveIncomeMultiplier > Easier.PassiveIncomeMultiplier);
		TestTrue(TEXT("Starting points never drop") + Step,
		         Harder.StartingPointsMultiplier >= Easier.StartingPointsMultiplier);
		TestTrue(TEXT("Attacks come sooner") + Step, Harder.AttackCooldownMultiplier < Easier.AttackCooldownMultiplier);
		TestTrue(TEXT("Attack groups never shrink") + Step, Harder.AttackSizeMultiplier >= Easier.AttackSizeMultiplier);
	}
	TestEqual(TEXT("Only Ironman promotes at once"),
	          Settings->GetForDifficulty(ERTSGameDifficulty::Brutal).StartingVeterancyRanks, 0);
	TestEqual(TEXT("Ironman units start one rank up"),
	          Settings->GetForDifficulty(ERTSGameDifficulty::Ironman).StartingVeterancyRanks, 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkirmishDifficultyAttackTimingTest,
	"RTS.Skirmish.Difficulty.AttackTiming",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSkirmishDifficultyAttackTimingTest::RunTest(const FString& Parameters)
{
	const USkirmishDifficultyBonusSettings* const Settings = GetDefault<USkirmishDifficultyBonusSettings>();
	int32 Minimum = 2;
	int32 Maximum = 6;
	double Cooldown = 30.0;
	USkirmishDifficultyBonusComponent::ScaleAttackTiming(Settings->GetForDifficulty(ERTSGameDifficulty::NewToRTS),
	                                                     Minimum, Maximum, Cooldown);
	TestEqual(TEXT("No bonus keeps the smallest group"), Minimum, 2);
	TestEqual(TEXT("No bonus keeps the largest group"), Maximum, 6);
	TestEqual(TEXT("No bonus keeps the cooldown"), Cooldown, 30.0);

	USkirmishDifficultyBonusComponent::ScaleAttackTiming(Settings->GetForDifficulty(ERTSGameDifficulty::Ironman),
	                                                     Minimum, Maximum, Cooldown);
	TestEqual(TEXT("Ironman sends bigger smallest groups"), Minimum, 3);
	TestEqual(TEXT("Ironman sends bigger largest groups"), Maximum, 8);
	TestEqual(TEXT("Ironman attacks sooner"), Cooldown, 18.0, 0.001);

	int32 Single = 1;
	int32 SingleMaximum = 1;
	double ShortCooldown = 20.0;
	FSkirmishDifficultyBonus Shrinking;
	Shrinking.AttackSizeMultiplier = 0.2f;
	USkirmishDifficultyBonusComponent::ScaleAttackTiming(Shrinking, Single, SingleMaximum, ShortCooldown);
	TestEqual(TEXT("A group never drops below one unit"), Single, 1);
	TestTrue(TEXT("The largest group is never below the smallest"), SingleMaximum >= Single);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkirmishDifficultyIncomeMultiplierTest,
	"RTS.Skirmish.Difficulty.IncomeMultipliers",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSkirmishDifficultyIncomeMultiplierTest::RunTest(const FString& Parameters)
{
	UEnemyStrategicAIComponent* const Strategy = NewObject<UEnemyStrategicAIComponent>();
	TestEqual(TEXT("Mission AIs harvest without a bonus"), Strategy->GetHarvestIncomeMultiplier(), 1.f);
	TestEqual(TEXT("Mission AIs earn without a bonus"), Strategy->GetPassiveIncomeMultiplier(), 1.f);
	Strategy->SetIncomeMultipliers(1.75f, 1.5f);
	TestEqual(TEXT("The harvest bonus is kept"), Strategy->GetHarvestIncomeMultiplier(), 1.75f);
	TestEqual(TEXT("The passive bonus is kept"), Strategy->GetPassiveIncomeMultiplier(), 1.5f);
	Strategy->SetIncomeMultipliers(0.f, -1.f);
	TestTrue(TEXT("Income never stops through a multiplier"),
	         Strategy->GetHarvestIncomeMultiplier() > 0.f && Strategy->GetPassiveIncomeMultiplier() > 0.f);
	return true;
}

#endif
