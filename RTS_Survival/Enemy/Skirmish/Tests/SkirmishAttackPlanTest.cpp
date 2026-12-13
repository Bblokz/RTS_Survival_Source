// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishAttackPlan.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishDecisionTree.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishPersonality.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishPersonalitySettings.h"
#include "RTS_Survival/Game/Difficulty/GameDifficulty.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace SkirmishAttackPlanTest
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	// The attacking side's base, far west of the base under attack (which lies round the origin).
	const FVector AttackerBase(-30000.0, 0.0, 0.0);
	constexpr double AngleTolerance = 0.01;
	constexpr double DistanceTolerance = 1.0;

	/** A wave with two far-apart structures, enough free units for three groups of two and a 30 s cooldown. */
	FSkirmishSplitWave MakeWave(const int32 TargetCount, const int32 FreeUnits)
	{
		FSkirmishSplitWave Wave;
		Wave.TargetCount = TargetCount;
		Wave.FreeUnits = FreeUnits;
		Wave.MaximumGroup = 6;
		Wave.UnitsPerProng = 2;
		Wave.Cooldown = 30.0;
		return Wave;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkirmishAttackPlanTargetsTest, "RTS.Skirmish.AttackPlan.ChoosesSeparateTargets",
	SkirmishAttackPlanTest::Flags)

bool FSkirmishAttackPlanTargetsTest::RunTest(const FString& Parameters)
{
	using namespace SkirmishAttackPlanTest;
	// A core of three buildings, an outpost to the east and one to the south.
	const TArray<FVector> SpreadBase = {
		FVector(0.0, 0.0, 0.0), FVector(1000.0, 0.0, 0.0), FVector(0.0, 1500.0, 0.0),
		FVector(6000.0, 0.0, 0.0), FVector(0.0, -7000.0, 0.0)
	};
	const TArray<int32> ThreeTargets = SkirmishAttackPlan::ChooseProngTargets(SpreadBase, AttackerBase, 3);
	TestEqual(TEXT("A spread base gives three groups a structure each"), ThreeTargets.Num(), 3);
	if (ThreeTargets.Num() == 3)
	{
		TestEqual(TEXT("The main group takes the structure nearest to the attacker"), ThreeTargets[0], 0);
		TestEqual(TEXT("The second group takes the structure furthest from the main target"), ThreeTargets[1], 4);
		TestEqual(TEXT("The third group takes the remaining outpost, not a core building"), ThreeTargets[2], 3);
	}
	TestEqual(TEXT("No more targets than asked for"),
	          SkirmishAttackPlan::ChooseProngTargets(SpreadBase, AttackerBase, 2).Num(), 2);

	const TArray<FVector> TightBase = {FVector(0.0, 0.0, 0.0), FVector(1500.0, 0.0, 0.0), FVector(0.0, 2000.0, 0.0)};
	TestEqual(TEXT("A base on one spot is one target: no split"),
	          SkirmishAttackPlan::ChooseProngTargets(TightBase, AttackerBase, 3).Num(), 1);

	// Every building within reach of the next, the row as a whole 75 m long.
	const TArray<FVector> ChainedBase = {
		FVector(0.0, 0.0, 0.0), FVector(2500.0, 0.0, 0.0), FVector(5000.0, 0.0, 0.0), FVector(7500.0, 0.0, 0.0)
	};
	const TArray<int32> ChainTargets = SkirmishAttackPlan::ChooseProngTargets(ChainedBase, AttackerBase, 3);
	TestEqual(TEXT("A chained base still has two ends to attack"), ChainTargets.Num(), 2);
	if (ChainTargets.Num() == 2)
	{
		TestEqual(TEXT("Chain: near end first"), ChainTargets[0], 0);
		TestEqual(TEXT("Chain: far end second"), ChainTargets[1], 3);
	}
	for (int32 First = 0; First < ThreeTargets.Num(); ++First)
	{
		for (int32 Second = First + 1; Second < ThreeTargets.Num(); ++Second)
		{
			TestTrue(TEXT("Picked structures lie a group's reach apart"),
			         FVector::Dist2D(SpreadBase[ThreeTargets[First]], SpreadBase[ThreeTargets[Second]])
			         >= SkirmishAttackPlan::MinTargetSeparation);
		}
	}
	TestEqual(TEXT("No known structure, no target"),
	          SkirmishAttackPlan::ChooseProngTargets(TArray<FVector>(), AttackerBase, 3).Num(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkirmishAttackPlanSplitDecisionTest, "RTS.Skirmish.AttackPlan.SplitDecision",
	SkirmishAttackPlanTest::Flags)

bool FSkirmishAttackPlanSplitDecisionTest::RunTest(const FString& Parameters)
{
	using namespace SkirmishAttackPlanTest;
	const FSkirmishAttackSplitRule TwoProngs{2, 0.5f};
	const FSkirmishAttackSplitRule ThreeProngs{3, 1.f};
	constexpr float WinningRoll = 0.2f;
	constexpr float LosingRoll = 0.7f;
	constexpr double Now = 100.0;

	FSkirmishSplitHold Hold;
	FSkirmishSplitDecision Decision = SkirmishAttackPlan::StepSplit(Hold, TwoProngs, MakeWave(2, 6), LosingRoll, Now);
	TestTrue(TEXT("A lost roll sends a normal wave"), Decision.Step == ESkirmishSplitStep::SendSingle);
	TestFalse(TEXT("A lost roll holds nothing"), Hold.bActive);

	Decision = SkirmishAttackPlan::StepSplit(Hold, TwoProngs, MakeWave(2, 6), WinningRoll, Now);
	TestTrue(TEXT("A won roll with units and targets splits"), Decision.Step == ESkirmishSplitStep::SendSplit);
	TestEqual(TEXT("Two groups"), Decision.Prongs, 2);

	Decision = SkirmishAttackPlan::StepSplit(Hold, ThreeProngs, MakeWave(3, 6), WinningRoll, Now);
	TestEqual(TEXT("Six units fill three groups of two"), Decision.Prongs, 3);
	Decision = SkirmishAttackPlan::StepSplit(Hold, ThreeProngs, MakeWave(3, 5), WinningRoll, Now);
	TestEqual(TEXT("Five units fill only two groups: every group keeps its minimum"), Decision.Prongs, 2);
	Decision = SkirmishAttackPlan::StepSplit(Hold, ThreeProngs, MakeWave(2, 6), WinningRoll, Now);
	TestEqual(TEXT("Never more groups than separate targets"), Decision.Prongs, 2);

	FSkirmishSplitWave SmallMaximum = MakeWave(3, 10);
	SmallMaximum.MaximumGroup = 4;
	Decision = SkirmishAttackPlan::StepSplit(Hold, ThreeProngs, SmallMaximum, WinningRoll, Now);
	TestEqual(TEXT("The wave's largest group caps the number of groups"), Decision.Prongs, 2);

	Decision = SkirmishAttackPlan::StepSplit(Hold, ThreeProngs, MakeWave(1, 6), 0.f, Now);
	TestTrue(TEXT("One target is never split"), Decision.Step == ESkirmishSplitStep::SendSingle);
	Decision = SkirmishAttackPlan::StepSplit(Hold, FSkirmishAttackSplitRule(), MakeWave(3, 6), 0.f, Now);
	TestTrue(TEXT("A side that may not split never does"), Decision.Step == ESkirmishSplitStep::SendSingle);

	FSkirmishSplitWave TooSmallToSplit = MakeWave(2, 3);
	TooSmallToSplit.MaximumGroup = 3;
	Decision = SkirmishAttackPlan::StepSplit(Hold, TwoProngs, TooSmallToSplit, WinningRoll, Now);
	TestTrue(TEXT("A wave that can never fill two groups goes at once"), Decision.Step == ESkirmishSplitStep::SendSingle);
	TestFalse(TEXT("...and holds nothing"), Hold.bActive);

	FSkirmishSplitWave MassedWave = MakeWave(2, 3);
	MassedWave.bIsMassedWave = true;
	Decision = SkirmishAttackPlan::StepSplit(Hold, TwoProngs, MassedWave, WinningRoll, Now);
	TestTrue(TEXT("A saved wave does not wait a second time"), Decision.Step == ESkirmishSplitStep::SendSingle);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkirmishAttackPlanSplitHoldTest, "RTS.Skirmish.AttackPlan.SplitHoldIsBounded",
	SkirmishAttackPlanTest::Flags)

bool FSkirmishAttackPlanSplitHoldTest::RunTest(const FString& Parameters)
{
	using namespace SkirmishAttackPlanTest;
	const FSkirmishAttackSplitRule Rule{2, 0.5f};
	constexpr float WinningRoll = 0.2f;
	constexpr float LosingRoll = 0.99f;
	constexpr double HoldStart = 100.0;
	const FSkirmishSplitWave ShortWave = MakeWave(2, 3);
	const double HoldEnd = HoldStart + ShortWave.Cooldown * SkirmishAttackPlan::SplitHoldMaxCooldowns;

	FSkirmishSplitHold Hold;
	FSkirmishSplitDecision Decision = SkirmishAttackPlan::StepSplit(Hold, Rule, ShortWave, WinningRoll, HoldStart);
	TestTrue(TEXT("A won roll with too few units holds the wave"), Decision.Step == ESkirmishSplitStep::Hold);
	TestTrue(TEXT("The hold is remembered"), Hold.bActive);
	TestEqual(TEXT("...with its start time"), Hold.HeldSince, HoldStart);

	Decision = SkirmishAttackPlan::StepSplit(Hold, Rule, ShortWave, LosingRoll, HoldStart + 4.0);
	TestTrue(TEXT("The roll is not taken again while holding"), Decision.Step == ESkirmishSplitStep::Hold);
	TestEqual(TEXT("The hold keeps its start time"), Hold.HeldSince, HoldStart);

	FSkirmishSplitHold FilledHold = Hold;
	Decision = SkirmishAttackPlan::StepSplit(FilledHold, Rule, MakeWave(2, 4), LosingRoll, HoldStart + 20.0);
	TestTrue(TEXT("The held wave splits as soon as the units are there"), Decision.Step == ESkirmishSplitStep::SendSplit);
	TestFalse(TEXT("Sending ends the hold"), FilledHold.bActive);

	FSkirmishSplitHold ExpiringHold = Hold;
	Decision = SkirmishAttackPlan::StepSplit(ExpiringHold, Rule, ShortWave, LosingRoll, HoldEnd - 1.0);
	TestTrue(TEXT("Still holding just before the bound"), Decision.Step == ESkirmishSplitStep::Hold);
	Decision = SkirmishAttackPlan::StepSplit(ExpiringHold, Rule, ShortWave, LosingRoll, HoldEnd);
	TestTrue(TEXT("At the bound the wave goes as a normal attack"), Decision.Step == ESkirmishSplitStep::SendSingle);
	TestFalse(TEXT("The bound ends the hold"), ExpiringHold.bActive);

	FSkirmishSplitHold LostTargetHold = Hold;
	Decision = SkirmishAttackPlan::StepSplit(LostTargetHold, Rule, MakeWave(1, 3), LosingRoll, HoldStart + 8.0);
	TestTrue(TEXT("A hold ends when only one target is left"), Decision.Step == ESkirmishSplitStep::SendSingle);
	TestFalse(TEXT("...and is forgotten"), LostTargetHold.bActive);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkirmishAttackPlanGroupSizesTest, "RTS.Skirmish.AttackPlan.GroupSizes",
	SkirmishAttackPlanTest::Flags)

bool FSkirmishAttackPlanGroupSizesTest::RunTest(const FString& Parameters)
{
	const TArray<int32> SevenOverThree = SkirmishAttackPlan::SplitGroupSizes(7, 3);
	TestTrue(TEXT("Seven units over three groups: the main group gets the odd one"),
	         SevenOverThree == TArray<int32>({3, 2, 2}));
	TestTrue(TEXT("Four over two"), SkirmishAttackPlan::SplitGroupSizes(4, 2) == TArray<int32>({2, 2}));
	TestTrue(TEXT("Five over two"), SkirmishAttackPlan::SplitGroupSizes(5, 2) == TArray<int32>({3, 2}));
	TestTrue(TEXT("One group keeps everything"), SkirmishAttackPlan::SplitGroupSizes(6, 1) == TArray<int32>({6}));
	TestEqual(TEXT("No groups, no sizes"), SkirmishAttackPlan::SplitGroupSizes(6, 0).Num(), 0);
	TestEqual(TEXT("A personality that attacks with one unit still needs two per group"),
	          SkirmishAttackPlan::GetUnitsPerProng(1), SkirmishAttackPlan::MinUnitsPerProng);
	TestEqual(TEXT("A larger personality minimum holds per group"), SkirmishAttackPlan::GetUnitsPerProng(4), 4);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkirmishAttackPlanStagingGeometryTest, "RTS.Skirmish.AttackPlan.StagingGeometry",
	SkirmishAttackPlanTest::Flags)

bool FSkirmishAttackPlanStagingGeometryTest::RunTest(const FString& Parameters)
{
	using namespace SkirmishAttackPlanTest;
	using namespace SkirmishAttackPlan;
	double BaseRadius = 0.0;
	const FVector Centre = GetBaseCentre(TArray<FVector>({FVector(-1000.0, 0.0, 0.0), FVector(1000.0, 0.0, 0.0)}),
	                                     BaseRadius);
	TestTrue(TEXT("The centre lies between the structures"), Centre.Equals(FVector::ZeroVector, DistanceTolerance));
	TestEqual(TEXT("The radius reaches the outermost structure"), BaseRadius, 1000.0, DistanceTolerance);

	// Main target on the attacker's side, second target on the base's north side (+Y).
	const TArray<double> Flanking = GetStagingBearingOffsets(
		TArray<FVector>({FVector(-1000.0, 0.0, 0.0), FVector(0.0, 3000.0, 0.0)}), Centre, AttackerBase);
	TestEqual(TEXT("The main group comes straight from its own side"), Flanking[0], 0.0, AngleTolerance);
	TestEqual(TEXT("The second group goes a quarter round the base"), FMath::Abs(Flanking[1]), 90.0, AngleTolerance);
	const FVector MainStaging = GetStagingLocation(Centre, BaseRadius, AttackerBase, Flanking[0]);
	const FVector FlankStaging = GetStagingLocation(Centre, BaseRadius, AttackerBase, Flanking[1]);
	TestEqual(TEXT("Groups gather the stand-off outside the base"), FVector::Dist2D(Centre, MainStaging),
	          BaseRadius + StagingStandOff, DistanceTolerance);
	TestTrue(TEXT("The main group gathers between the two bases"), MainStaging.X < -BaseRadius);
	TestTrue(TEXT("The flank group gathers on its target's side"), FlankStaging.Y > BaseRadius);
	TestEqual(TEXT("A nearer stand-off can be asked for"),
	          FVector::Dist2D(Centre, GetStagingLocation(Centre, BaseRadius, AttackerBase, 0.0, 4000.0)),
	          BaseRadius + 4000.0, DistanceTolerance);

	const TArray<double> Behind = GetStagingBearingOffsets(TArray<FVector>({FVector(5000.0, 0.0, 0.0)}), Centre,
	                                                       AttackerBase);
	TestEqual(TEXT("A target behind the base: the group stops at the flank limit, it never crosses the base"),
	          FMath::Abs(Behind[0]), MaxFlankDegrees, AngleTolerance);
	const TArray<double> OnCentre = GetStagingBearingOffsets(TArray<FVector>({Centre}), Centre, AttackerBase);
	TestEqual(TEXT("A target on the centre has no side of its own"), OnCentre[0], 0.0, AngleTolerance);

	// Two targets both on the attacker's side, 10 m apart sideways: the same bearing within a few degrees.
	const TArray<double> Crowded = GetStagingBearingOffsets(
		TArray<FVector>({FVector(-3000.0, 500.0, 0.0), FVector(-3000.0, -500.0, 0.0)}), Centre, AttackerBase);
	TestEqual(TEXT("Crowded groups are spread apart"), FMath::Abs(Crowded[0] - Crowded[1]),
	          MinStagingSeparationDegrees, AngleTolerance);
	TestTrue(TEXT("Spreading keeps each group on its own target's side"), Crowded[0] * Crowded[1] < 0.0);

	const TArray<double> ThreeCrowded = GetStagingBearingOffsets(
		TArray<FVector>({FVector(-3000.0, 0.0, 0.0), FVector(-3000.0, 300.0, 0.0), FVector(-3000.0, -300.0, 0.0)}),
		Centre, AttackerBase);
	TArray<double> SortedThree = ThreeCrowded;
	SortedThree.Sort();
	TestTrue(TEXT("Three crowded groups each keep the separation"),
	         SortedThree[1] - SortedThree[0] >= MinStagingSeparationDegrees - AngleTolerance
	         && SortedThree[2] - SortedThree[1] >= MinStagingSeparationDegrees - AngleTolerance);

	// Both targets far round the same flank: spreading must not push a group past the flank limit.
	const TArray<double> SameFlank = GetStagingBearingOffsets(
		TArray<FVector>({FVector(1000.0, 5000.0, 0.0), FVector(500.0, 5000.0, 0.0)}), Centre, AttackerBase);
	TestTrue(TEXT("Spread groups stay inside the flank limit"),
	         FMath::Abs(SameFlank[0]) <= MaxFlankDegrees + AngleTolerance
	         && FMath::Abs(SameFlank[1]) <= MaxFlankDegrees + AngleTolerance);
	TestTrue(TEXT("...and still keep the separation"),
	         FMath::Abs(SameFlank[0] - SameFlank[1]) >= MinStagingSeparationDegrees - AngleTolerance);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkirmishAttackPlanStagingLaunchTest, "RTS.Skirmish.AttackPlan.StagingLaunch",
	SkirmishAttackPlanTest::Flags)

bool FSkirmishAttackPlanStagingLaunchTest::RunTest(const FString& Parameters)
{
	using namespace SkirmishAttackPlan;
	const TArray<bool> AllStaged = {true, true};
	const TArray<bool> OneOnItsWay = {true, false};
	const TArray<bool> NoneStaged = {false, false};
	constexpr double BeforeFirstCheck = StagingFirstCheckSeconds - 2.0;
	constexpr double WhileGathering = StagingFirstCheckSeconds + 4.0;

	TestFalse(TEXT("A group without units is never in place"), GetIsProngStaged(0, 0));
	TestFalse(TEXT("A group with a unit on its way is not in place"), GetIsProngStaged(3, 2));
	TestTrue(TEXT("A group whose units all arrived or stopped is in place"), GetIsProngStaged(3, 3));

	TestTrue(TEXT("No launch right after the order: the units have not started yet"),
	         StepStaging(AllStaged, true, BeforeFirstCheck) == ESkirmishStagingStep::Wait);
	TestTrue(TEXT("All groups in place: they go in together"),
	         StepStaging(AllStaged, false, WhileGathering) == ESkirmishStagingStep::LaunchAllStaged);
	TestTrue(TEXT("One group on its way: the others wait for it"),
	         StepStaging(OneOnItsWay, false, WhileGathering) == ESkirmishStagingStep::Wait);
	TestTrue(TEXT("A group in a fight: everyone goes in now"),
	         StepStaging(OneOnItsWay, true, WhileGathering) == ESkirmishStagingStep::LaunchContact);
	TestTrue(TEXT("Just before the timeout the groups still wait"),
	         StepStaging(NoneStaged, false, StagingTimeoutSeconds - 1.0) == ESkirmishStagingStep::Wait);
	TestTrue(TEXT("At the timeout they go in, gathered or not"),
	         StepStaging(NoneStaged, false, StagingTimeoutSeconds) == ESkirmishStagingStep::LaunchTimeout);
	TestEqual(TEXT("Launch reasons are logged by name"), FString(ToString(ESkirmishStagingStep::LaunchContact)),
	          FString(TEXT("contact")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkirmishAttackPlanSplitRulesTest, "RTS.Skirmish.AttackPlan.SplitRules",
	SkirmishAttackPlanTest::Flags)

bool FSkirmishAttackPlanSplitRulesTest::RunTest(const FString& Parameters)
{
	using namespace SkirmishAttackPlan;
	constexpr bool bTurtle = true;
	constexpr bool bNoTurtle = false;
	const FSkirmishAttackSplitRule Aggressive = GetPersonalitySplitRule(ESkirmishPersonality::Aggressive);
	const FSkirmishAttackSplitRule Balanced = GetPersonalitySplitRule(ESkirmishPersonality::Balanced);
	const FSkirmishAttackSplitRule Defensive = GetPersonalitySplitRule(ESkirmishPersonality::Defensive);
	TestEqual(TEXT("Aggressive may send three groups"), Aggressive.MaxProngs, MaxProngsAllowed);
	TestTrue(TEXT("Aggressive splits most often, Defensive least"),
	         Aggressive.SplitChance > Balanced.SplitChance && Balanced.SplitChance > Defensive.SplitChance);
	TestEqual(TEXT("Steamroller keeps one fist"), GetPersonalitySplitRule(ESkirmishPersonality::Steamroller).MaxProngs, 1);

	const FSkirmishAttackSplitRule Easiest = ResolveSplitRule(ESkirmishPersonality::Aggressive, bNoTurtle, nullptr,
	                                                          ERTSGameDifficulty::NewToRTS);
	TestEqual(TEXT("New To RTS never splits"), Easiest.MaxProngs, 1);
	TestEqual(TEXT("...and has no chance to"), Easiest.SplitChance, 0.f);
	TestEqual(TEXT("Normal uses the personality's rule"),
	          ResolveSplitRule(ESkirmishPersonality::Aggressive, bNoTurtle, nullptr, ERTSGameDifficulty::Normal).MaxProngs,
	          Aggressive.MaxProngs);
	TestEqual(TEXT("A Turtle never splits"),
	          ResolveSplitRule(ESkirmishPersonality::Aggressive, bTurtle, nullptr, ERTSGameDifficulty::Brutal).MaxProngs, 1);

	FSkirmishAttackStyle Style;
	TestFalse(TEXT("An option leaves the split rule to the personality unless it says otherwise"),
	          Style.bOverrideSplitAttacks);
	TestEqual(TEXT("An option without its own rule keeps the personality's"),
	          ResolveSplitRule(ESkirmishPersonality::Defensive, bNoTurtle, &Style, ERTSGameDifficulty::Hard).MaxProngs,
	          Defensive.MaxProngs);
	Style.bOverrideSplitAttacks = true;
	Style.MaxAttackProngs = 2;
	Style.SplitAttackChance = 0.9f;
	const FSkirmishAttackSplitRule Overridden = ResolveSplitRule(ESkirmishPersonality::Steamroller, bNoTurtle, &Style,
	                                                             ERTSGameDifficulty::Hard);
	TestEqual(TEXT("An option can let a Steamroller split"), Overridden.MaxProngs, 2);
	TestEqual(TEXT("...with its own chance"), Overridden.SplitChance, 0.9f);
	TestEqual(TEXT("An option cannot make New To RTS split"),
	          ResolveSplitRule(ESkirmishPersonality::Steamroller, bNoTurtle, &Style, ERTSGameDifficulty::NewToRTS).MaxProngs,
	          1);

	const FSkirmishAttackStyle Clamped = SkirmishDecisionTree::ClampAttackStyle(ESkirmishPersonality::Balanced, Style);
	TestTrue(TEXT("The style clamp keeps the split override"), Clamped.bOverrideSplitAttacks);
	TestEqual(TEXT("The style clamp keeps the group count"), Clamped.MaxAttackProngs, 2);
	TestEqual(TEXT("The style clamp keeps the chance"), Clamped.SplitAttackChance, 0.9f);

	Style.MaxAttackProngs = 7;
	Style.SplitAttackChance = 3.f;
	const FSkirmishAttackSplitRule OutOfRange = ResolveSplitRule(ESkirmishPersonality::Balanced, bNoTurtle, &Style,
	                                                             ERTSGameDifficulty::Hard);
	TestEqual(TEXT("Group count is capped"), OutOfRange.MaxProngs, MaxProngsAllowed);
	TestEqual(TEXT("Chance is capped"), OutOfRange.SplitChance, 1.f);
	Style.MaxAttackProngs = 1;
	TestEqual(TEXT("One group means no chance to split"),
	          ResolveSplitRule(ESkirmishPersonality::Aggressive, bNoTurtle, &Style, ERTSGameDifficulty::Hard).SplitChance,
	          0.f);
	return true;
}

#endif
