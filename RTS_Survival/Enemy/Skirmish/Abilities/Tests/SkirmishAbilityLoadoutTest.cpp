// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"
#include "RTS_Survival/Enemy/Skirmish/Abilities/SkirmishAbilityLoadoutRules.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace SkirmishAbilityLoadoutTests
{
	// Enough draws that a weighted candidate would surely show up if a rule let it through.
	constexpr int32 DrawCount = 300;
	constexpr double SecondsPerMinute = 60.0;
	constexpr double Tolerance = 0.01;

	const ERTSGameDifficulty AllDifficulties[] = {
		ERTSGameDifficulty::NewToRTS, ERTSGameDifficulty::Normal, ERTSGameDifficulty::Hard, ERTSGameDifficulty::Brutal,
		ERTSGameDifficulty::Ironman
	};

	const FSkirmishAbilitySlot* FindSlot(const FSkirmishAbilityLoadoutTuning& Tuning, const TCHAR* Name)
	{
		return Tuning.Slots.FindByPredicate([Name](const FSkirmishAbilitySlot& Slot)
		{
			return Slot.SlotName == FName(Name);
		});
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkirmishAbilityLoadoutSlotCountTest, "RTS.Skirmish.Abilities.SlotsPerDifficulty",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSkirmishAbilityLoadoutSlotCountTest::RunTest(const FString& Parameters)
{
	using namespace SkirmishAbilityLoadoutTests;
	const FSkirmishAbilityLoadoutTuning Tuning;
	const int32 Expected[] = {2, 3, 4, 5, 6};
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(AllDifficulties); ++Index)
	{
		FRandomStream Random(Index + 1);
		const TArray<FSkirmishDrawnAbility> Loadout = SkirmishAbilityLoadoutRules::DrawLoadout(
			Tuning, AllDifficulties[Index], Random);
		TestEqual(FString::Printf(TEXT("Slots on difficulty %d"), Index), Loadout.Num(), Expected[Index]);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkirmishAbilityLoadoutTimingTest, "RTS.Skirmish.Abilities.EasyDifficultiesShareTiming",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSkirmishAbilityLoadoutTimingTest::RunTest(const FString& Parameters)
{
	using namespace SkirmishAbilityLoadoutTests;
	const FSkirmishAbilityLoadoutTuning Tuning;
	const FSkirmishAbilityDifficultyTiming& NewToRTS = Tuning.GetTiming(ERTSGameDifficulty::NewToRTS);
	const FSkirmishAbilityDifficultyTiming& Normal = Tuning.GetTiming(ERTSGameDifficulty::Normal);
	TestEqual(TEXT("Same time multiplier"), NewToRTS.TimeMultiplier, Normal.TimeMultiplier);
	TestEqual(TEXT("Same cooldown multiplier"), NewToRTS.CooldownMultiplier, Normal.CooldownMultiplier);
	TestEqual(TEXT("Same strike gap"), NewToRTS.MinSecondsBetweenStrikes, Normal.MinSecondsBetweenStrikes);
	const FSkirmishAbilitySlot* const Recon = FindSlot(Tuning, TEXT("Recon"));
	if (not TestNotNull(TEXT("Recon slot"), Recon))
	{
		return false;
	}
	TestEqual(TEXT("Recon at 4 minutes on New To RTS"),
	          SkirmishAbilityLoadoutRules::GetUnlockSeconds(*Recon, NewToRTS), 4.0 * SecondsPerMinute, Tolerance);
	TestEqual(TEXT("Recon at 4 minutes on Normal"),
	          SkirmishAbilityLoadoutRules::GetUnlockSeconds(*Recon, Normal), 4.0 * SecondsPerMinute, Tolerance);
	const double IronmanRecon = SkirmishAbilityLoadoutRules::GetUnlockSeconds(
		*Recon, Tuning.GetTiming(ERTSGameDifficulty::Ironman));
	TestTrue(TEXT("Recon earlier on Ironman"), IronmanRecon < 4.0 * SecondsPerMinute);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkirmishAbilityLoadoutDrawTest, "RTS.Skirmish.Abilities.DrawRules",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSkirmishAbilityLoadoutDrawTest::RunTest(const FString& Parameters)
{
	using namespace SkirmishAbilityLoadoutTests;
	const FSkirmishAbilityLoadoutTuning Tuning;
	bool bNukeBelowIronman = false;
	bool bDuplicate = false;
	bool bNukeOnIronman = false;
	TSet<EGlobalAbility> LightStrikesSeen;
	for (int32 Seed = 0; Seed < DrawCount; ++Seed)
	{
		FRandomStream BrutalRandom(Seed);
		for (const FSkirmishDrawnAbility& Drawn : SkirmishAbilityLoadoutRules::DrawLoadout(
			     Tuning, ERTSGameDifficulty::Brutal, BrutalRandom))
		{
			bNukeBelowIronman |= Drawn.Ability == EGlobalAbility::GA_SovietRadixiteNuke;
			if (Tuning.Slots[Drawn.SlotIndex].SlotName == FName(TEXT("LightStrike")))
			{
				LightStrikesSeen.Add(Drawn.Ability);
			}
		}
		FRandomStream IronmanRandom(Seed);
		TSet<EGlobalAbility> InLoadout;
		for (const FSkirmishDrawnAbility& Drawn : SkirmishAbilityLoadoutRules::DrawLoadout(
			     Tuning, ERTSGameDifficulty::Ironman, IronmanRandom))
		{
			bDuplicate |= InLoadout.Contains(Drawn.Ability);
			InLoadout.Add(Drawn.Ability);
			bNukeOnIronman |= Drawn.Ability == EGlobalAbility::GA_SovietRadixiteNuke;
		}
	}
	TestFalse(TEXT("The nuke is never drawn below Ironman"), bNukeBelowIronman);
	TestTrue(TEXT("The nuke can be drawn on Ironman"), bNukeOnIronman);
	TestFalse(TEXT("A loadout holds every ability once"), bDuplicate);
	TestEqual(TEXT("Every light strike candidate gets drawn"), LightStrikesSeen.Num(), 3);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkirmishAbilityLoadoutTargetTest, "RTS.Skirmish.Abilities.TargetRules",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSkirmishAbilityLoadoutTargetTest::RunTest(const FString& Parameters)
{
	using namespace SkirmishAbilityLoadoutTests;
	const FSkirmishAbilityLoadoutTuning Tuning;
	const FSkirmishAbilitySlot* const Heavy = FindSlot(Tuning, TEXT("Heavy"));
	const FSkirmishAbilitySlot* const Recon = FindSlot(Tuning, TEXT("Recon"));
	const FSkirmishAbilitySlot* const Light = FindSlot(Tuning, TEXT("LightStrike"));
	if (not TestNotNull(TEXT("Heavy slot"), Heavy) || not TestNotNull(TEXT("Recon slot"), Recon)
		|| not TestNotNull(TEXT("Light slot"), Light))
	{
		return false;
	}
	using ETarget = ESkirmishAbilityTarget;
	const double Late = 60.0 * SecondsPerMinute;
	TestFalse(TEXT("Normal: no base strikes, however late"), SkirmishAbilityLoadoutRules::GetMayHitTarget(
		          *Heavy, Tuning.GetTiming(ERTSGameDifficulty::Normal), ETarget::Base, Late));
	TestFalse(TEXT("Hard: no base strikes before minute 20"), SkirmishAbilityLoadoutRules::GetMayHitTarget(
		          *Heavy, Tuning.GetTiming(ERTSGameDifficulty::Hard), ETarget::Base, 19.0 * SecondsPerMinute));
	TestTrue(TEXT("Hard: base strikes from minute 20"), SkirmishAbilityLoadoutRules::GetMayHitTarget(
		         *Heavy, Tuning.GetTiming(ERTSGameDifficulty::Hard), ETarget::Base, 20.0 * SecondsPerMinute));
	TestFalse(TEXT("Light strikes never hit a base"), SkirmishAbilityLoadoutRules::GetMayHitTarget(
		          *Light, Tuning.GetTiming(ERTSGameDifficulty::Ironman), ETarget::Base, Late));
	TestTrue(TEXT("Recon may look into a base on Normal"), SkirmishAbilityLoadoutRules::GetMayHitTarget(
		         *Recon, Tuning.GetTiming(ERTSGameDifficulty::Normal), ETarget::Base, 0.0));

	const TArray<FVector> Hostile = {FVector(10000.0, 0.0, 0.0)};
	const TArray<FVector> Own = {FVector(0.0, 0.0, 0.0)};
	TestTrue(TEXT("Beside a hostile structure: base"), SkirmishAbilityLoadoutRules::ClassifyTarget(
		         FVector(9000.0, 0.0, 0.0), Hostile, Own, Tuning.BaseRadius, Tuning.DefensiveRadius) == ETarget::Base);
	TestTrue(TEXT("Beside an own structure: defensive"), SkirmishAbilityLoadoutRules::ClassifyTarget(
		         FVector(1000.0, 0.0, 0.0), Hostile, Own, Tuning.BaseRadius, Tuning.DefensiveRadius) == ETarget::Defensive);
	TestTrue(TEXT("Between the bases: field"), SkirmishAbilityLoadoutRules::ClassifyTarget(
		         FVector(5000.0, 0.0, 0.0), Hostile, Own, Tuning.BaseRadius, Tuning.DefensiveRadius) == ETarget::Field);
	return true;
}

#endif
