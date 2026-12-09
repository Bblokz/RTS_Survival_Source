// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/Build.h"

#if WITH_DEV_AUTOMATION_TESTS && !UE_BUILD_SHIPPING

#include "Misc/AutomationTest.h"
#include "Misc/PackageName.h"
#include "RTS_Survival/Enemy/FreezeStrike/FreezeStrikeRules.h"
#include "RTS_Survival/Enemy/FreezeStrike/FreezeStrikeSettings.h"

namespace FreezeStrikeTestData
{
	constexpr float FirstStrikeDelaySeconds = 300.f;
	constexpr float MinSecondsBetweenStrikes = 240.f;
	constexpr float StrikeRadius = 1500.f;
	constexpr float VehicleWeight = 3.f;
	constexpr float SoldierWeight = 1.f;
	constexpr float Tolerance = 0.01f;

	FFreezeStrikeScheduleTuning MakeTuningWithoutJitter()
	{
		FFreezeStrikeScheduleTuning Tuning;
		Tuning.FirstStrikeDelaySeconds = FirstStrikeDelaySeconds;
		Tuning.MinSecondsBetweenStrikes = MinSecondsBetweenStrikes;
		Tuning.StrikeTimeJitterSeconds = 0.f;
		return Tuning;
	}

	FFreezeStrikeTargetCandidate MakeCandidate(const float X, const float Y, const float Weight)
	{
		FFreezeStrikeTargetCandidate Candidate;
		Candidate.Location = FVector(X, Y, 0.f);
		Candidate.Weight = Weight;
		return Candidate;
	}

	FFreezeStrikeTargetTuning MakeTargetTuning(const float MinClusterWeight)
	{
		FFreezeStrikeTargetTuning Tuning;
		Tuning.StrikeRadius = StrikeRadius;
		Tuning.MinClusterWeight = MinClusterWeight;
		return Tuning;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFreezeStrikeAllowedCountTest, "RTS.Enemy.FreezeStrike.StrikesAllowed",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FFreezeStrikeAllowedCountTest::RunTest(const FString& Parameters)
{
	constexpr int32 MaxStrikes = 6;
	TestEqual(TEXT("A count of 0 keeps the strike off"),
	          FreezeStrikeRules::GetStrikesAllowed(0, true, true, MaxStrikes), 0);
	TestEqual(TEXT("A campaign operation on its own level gets its strikes"),
	          FreezeStrikeRules::GetStrikesAllowed(3, true, true, MaxStrikes), 3);
	TestEqual(TEXT("A mission that was not launched from the world map gets none"),
	          FreezeStrikeRules::GetStrikesAllowed(3, false, true, MaxStrikes), 0);
	TestEqual(TEXT("Another level than the operation's gets none"),
	          FreezeStrikeRules::GetStrikesAllowed(3, true, false, MaxStrikes), 0);
	TestEqual(TEXT("The settings cap the count"),
	          FreezeStrikeRules::GetStrikesAllowed(40, true, true, MaxStrikes), MaxStrikes);
	TestEqual(TEXT("A negative count is no strike"),
	          FreezeStrikeRules::GetStrikesAllowed(-2, true, true, MaxStrikes), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFreezeStrikeScheduleTest, "RTS.Enemy.FreezeStrike.Schedule",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FFreezeStrikeScheduleTest::RunTest(const FString& Parameters)
{
	using namespace FreezeStrikeTestData;
	const FFreezeStrikeScheduleTuning Tuning = MakeTuningWithoutJitter();
	FFreezeStrikeScheduleState State;
	State.StrikesAllowed = 2;

	State.MissionSeconds = FirstStrikeDelaySeconds - 1.f;
	TestFalse(TEXT("No strike before the first-strike delay"), FreezeStrikeRules::GetShouldFireStrike(State, Tuning));
	State.MissionSeconds = FirstStrikeDelaySeconds;
	TestTrue(TEXT("The first strike fires once the delay has passed"),
	         FreezeStrikeRules::GetShouldFireStrike(State, Tuning));

	State.RetryNotBeforeMissionSeconds = FirstStrikeDelaySeconds + 20.f;
	TestFalse(TEXT("After an attempt without a target the schedule waits"),
	          FreezeStrikeRules::GetShouldFireStrike(State, Tuning));
	State.RetryNotBeforeMissionSeconds = 0.f;

	// The first strike came late: the second keeps its distance from it, not from the planned time.
	constexpr float LateFirstStrikeSeconds = FirstStrikeDelaySeconds + 200.f;
	State.StrikesFired = 1;
	State.LastStrikeMissionSeconds = LateFirstStrikeSeconds;
	State.MissionSeconds = FirstStrikeDelaySeconds + MinSecondsBetweenStrikes;
	TestFalse(TEXT("The second strike waits for the minimum time since the first"),
	          FreezeStrikeRules::GetShouldFireStrike(State, Tuning));
	State.MissionSeconds = LateFirstStrikeSeconds + MinSecondsBetweenStrikes;
	TestTrue(TEXT("The second strike fires after the minimum time"),
	         FreezeStrikeRules::GetShouldFireStrike(State, Tuning));

	State.StrikesFired = 2;
	State.MissionSeconds = LateFirstStrikeSeconds + 10.f * MinSecondsBetweenStrikes;
	TestFalse(TEXT("No strike beyond the mission's count"), FreezeStrikeRules::GetShouldFireStrike(State, Tuning));
	TestTrue(TEXT("The schedule is spent"), FreezeStrikeRules::GetIsScheduleSpent(State));

	const FFreezeStrikeScheduleState NoStrikes;
	TestTrue(TEXT("A mission without strikes is spent from the start"),
	         FreezeStrikeRules::GetIsScheduleSpent(NoStrikes));
	TestFalse(TEXT("A mission without strikes never fires"),
	          FreezeStrikeRules::GetShouldFireStrike(NoStrikes, Tuning));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFreezeStrikeSpacingTest, "RTS.Enemy.FreezeStrike.StrikeSpacing",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FFreezeStrikeSpacingTest::RunTest(const FString& Parameters)
{
	using namespace FreezeStrikeTestData;
	constexpr int32 Seed = 4711;
	constexpr float JitterSeconds = 60.f;
	constexpr int32 StrikesToCheck = 6;
	FFreezeStrikeScheduleTuning Tuning = MakeTuningWithoutJitter();
	TestEqual(TEXT("Without jitter the first strike is due at the delay"),
	          FreezeStrikeRules::GetEarliestStrikeMissionSeconds(0, Seed, Tuning), FirstStrikeDelaySeconds, Tolerance);
	TestEqual(TEXT("Without jitter the third strike is two spacings later"),
	          FreezeStrikeRules::GetEarliestStrikeMissionSeconds(2, Seed, Tuning),
	          FirstStrikeDelaySeconds + 2.f * MinSecondsBetweenStrikes, Tolerance);

	Tuning.StrikeTimeJitterSeconds = JitterSeconds;
	for (int32 StrikeIndex = 0; StrikeIndex < StrikesToCheck; ++StrikeIndex)
	{
		const float PlannedSeconds = FirstStrikeDelaySeconds + StrikeIndex * MinSecondsBetweenStrikes;
		const float DueSeconds = FreezeStrikeRules::GetEarliestStrikeMissionSeconds(StrikeIndex, Seed, Tuning);
		TestTrue(TEXT("Jitter only delays a strike, by at most the jitter time"),
		         DueSeconds >= PlannedSeconds && DueSeconds <= PlannedSeconds + JitterSeconds);
		TestEqual(TEXT("The same seed gives the same strike time"),
		          FreezeStrikeRules::GetEarliestStrikeMissionSeconds(StrikeIndex, Seed, Tuning), DueSeconds,
		          Tolerance);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFreezeStrikeTargetClusterTest, "RTS.Enemy.FreezeStrike.TargetCluster",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FFreezeStrikeTargetClusterTest::RunTest(const FString& Parameters)
{
	using namespace FreezeStrikeTestData;
	constexpr float MinClusterWeight = 6.f;
	constexpr float FarAway = 20000.f;
	TArray<FFreezeStrikeTargetCandidate> Candidates;
	// Three soldiers on their own, and two vehicles with a soldier far from them.
	Candidates.Add(MakeCandidate(0.f, 0.f, SoldierWeight));
	Candidates.Add(MakeCandidate(100.f, 0.f, SoldierWeight));
	Candidates.Add(MakeCandidate(0.f, 100.f, SoldierWeight));
	Candidates.Add(MakeCandidate(FarAway, 0.f, VehicleWeight));
	Candidates.Add(MakeCandidate(FarAway + 400.f, 0.f, VehicleWeight));
	Candidates.Add(MakeCandidate(FarAway + 200.f, 300.f, SoldierWeight));

	FFreezeStrikeTargetTuning Tuning = MakeTargetTuning(MinClusterWeight);
	FVector Target = FVector::ZeroVector;
	TestTrue(TEXT("The vehicle group is worth a strike"),
	         FreezeStrikeRules::TryPickTargetCluster(Candidates, Tuning, Target));
	// Weighted centre: (3 * 20000 + 3 * 20400 + 1 * 20200) / 7 and (1 * 300) / 7.
	TestEqual(TEXT("The strike is aimed at the weighted centre of the heaviest group (X)"),
	          static_cast<float>(Target.X), FarAway + 200.f, 1.f);
	TestEqual(TEXT("The strike is aimed at the weighted centre of the heaviest group (Y)"),
	          static_cast<float>(Target.Y), 300.f / 7.f, 1.f);

	Tuning.bHasHq = true;
	Tuning.HqLocation = FVector(FarAway, 0.f, 0.f);
	Tuning.HqSafeRadius = 3000.f;
	TestFalse(TEXT("With the heavy group at the HQ, the three soldiers are not worth a strike"),
	          FreezeStrikeRules::TryPickTargetCluster(Candidates, Tuning, Target));
	Tuning.MinClusterWeight = 3.f;
	TestTrue(TEXT("A lower minimum lets the soldiers be the target"),
	         FreezeStrikeRules::TryPickTargetCluster(Candidates, Tuning, Target));
	TestTrue(TEXT("The target is the group away from the HQ"), Target.X < StrikeRadius);

	const TArray<FFreezeStrikeTargetCandidate> NoCandidates;
	TestFalse(TEXT("No units, no target"),
	          FreezeStrikeRules::TryPickTargetCluster(NoCandidates, MakeTargetTuning(0.f), Target));
	TArray<FFreezeStrikeTargetCandidate> OneSoldier;
	OneSoldier.Add(MakeCandidate(500.f, 500.f, SoldierWeight));
	TestTrue(TEXT("Without a minimum weight (debug strike) a single soldier is a target"),
	         FreezeStrikeRules::TryPickTargetCluster(OneSoldier, MakeTargetTuning(0.f), Target));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFreezeStrikeUnitEffectTest, "RTS.Enemy.FreezeStrike.UnitEffect",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FFreezeStrikeUnitEffectTest::RunTest(const FString& Parameters)
{
	using namespace FreezeStrikeTestData;
	const FVector GroundZero(1000.f, 1000.f, 250.f);
	const FVector InsideOnAHill = GroundZero + FVector(StrikeRadius - 10.f, 0.f, 3000.f);
	const FVector Outside = GroundZero + FVector(StrikeRadius + 10.f, 0.f, 0.f);
	TestTrue(TEXT("Height does not matter: a unit on a hill inside the ring is hit"),
	         FreezeStrikeRules::GetIsInsideStrike(InsideOnAHill, GroundZero, StrikeRadius));
	TestFalse(TEXT("A unit that drove out is not hit"),
	          FreezeStrikeRules::GetIsInsideStrike(Outside, GroundZero, StrikeRadius));

	TestTrue(TEXT("A vehicle in the strike freezes"),
	         FreezeStrikeRules::GetUnitEffect(EFreezeStrikeUnitKind::Vehicle, true)
	         == EFreezeStrikeUnitEffect::FreezeInPlace);
	TestTrue(TEXT("A soldier in the strike is hurt"),
	         FreezeStrikeRules::GetUnitEffect(EFreezeStrikeUnitKind::Soldier, true)
	         == EFreezeStrikeUnitEffect::Damage);
	TestTrue(TEXT("A deployed building is spared"),
	         FreezeStrikeRules::GetUnitEffect(EFreezeStrikeUnitKind::DeployedBuilding, true)
	         == EFreezeStrikeUnitEffect::None);
	TestTrue(TEXT("A vehicle outside the strike is spared"),
	         FreezeStrikeRules::GetUnitEffect(EFreezeStrikeUnitKind::Vehicle, false)
	         == EFreezeStrikeUnitEffect::None);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFreezeStrikeFreezeDurationTest, "RTS.Enemy.FreezeStrike.FreezeDuration",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FFreezeStrikeFreezeDurationTest::RunTest(const FString& Parameters)
{
	using namespace FreezeStrikeTestData;
	constexpr float FullFreezeSeconds = 10.f;
	constexpr float EdgeFraction = 0.5f;
	const FVector GroundZero = FVector::ZeroVector;
	TestEqual(TEXT("Full freeze at ground zero"),
	          FreezeStrikeRules::GetVehicleFreezeSeconds(GroundZero, GroundZero, StrikeRadius, FullFreezeSeconds,
	                                                     EdgeFraction), FullFreezeSeconds, Tolerance);
	TestEqual(TEXT("The edge share at the rim"),
	          FreezeStrikeRules::GetVehicleFreezeSeconds(FVector(StrikeRadius, 0.f, 0.f), GroundZero, StrikeRadius,
	                                                     FullFreezeSeconds, EdgeFraction),
	          FullFreezeSeconds * EdgeFraction, Tolerance);
	TestEqual(TEXT("Halfway out the freeze is halfway between"),
	          FreezeStrikeRules::GetVehicleFreezeSeconds(FVector(StrikeRadius * 0.5f, 0.f, 0.f), GroundZero,
	                                                     StrikeRadius, FullFreezeSeconds, EdgeFraction),
	          FullFreezeSeconds * 0.75f, Tolerance);
	TestEqual(TEXT("No freeze outside the strike"),
	          FreezeStrikeRules::GetVehicleFreezeSeconds(FVector(StrikeRadius + 1.f, 0.f, 0.f), GroundZero,
	                                                     StrikeRadius, FullFreezeSeconds, EdgeFraction), 0.f,
	          Tolerance);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFreezeStrikeStructureTargetTest, "RTS.Enemy.FreezeStrike.StructureTarget",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FFreezeStrikeStructureTargetTest::RunTest(const FString& Parameters)
{
	using namespace FreezeStrikeTestData;
	constexpr float DefenseWeight = 3.f;
	constexpr float BuildingWeight = 2.f;
	const FVector DefenseLine(20000.f, 0.f, 0.f);
	const FVector LoneBuilding(-20000.f, 0.f, 0.f);
	FFreezeStrikeStructureTuning Tuning;
	Tuning.StrikeRadius = StrikeRadius;
	Tuning.RecentTargetWeightFactor = 0.25f;
	FVector Target = FVector::ZeroVector;

	TestFalse(TEXT("No structure, no target"),
	          FreezeStrikeRules::TryPickStructureTarget({}, {}, Tuning, Target));

	TArray<FFreezeStrikeTargetCandidate> Structures;
	Structures.Add({LoneBuilding, BuildingWeight});
	Structures.Add({DefenseLine, DefenseWeight});
	TestTrue(TEXT("A lone structure is a target"),
	         FreezeStrikeRules::TryPickStructureTarget(Structures, {}, Tuning, Target));
	TestTrue(TEXT("A defense is picked before another building"), Target.Equals(DefenseLine, Tolerance));

	TestTrue(TEXT("A target is found after a strike on the defense"),
	         FreezeStrikeRules::TryPickStructureTarget(Structures, {DefenseLine}, Tuning, Target));
	TestTrue(TEXT("The defense that was just hit gives way to the other building"),
	         Target.Equals(LoneBuilding, Tolerance));

	TestTrue(TEXT("A target is found when everything was hit"),
	         FreezeStrikeRules::TryPickStructureTarget(Structures, {DefenseLine, LoneBuilding}, Tuning, Target));
	TestTrue(TEXT("With everything hit the defense leads again"), Target.Equals(DefenseLine, Tolerance));

	Structures.Add({DefenseLine + FVector(StrikeRadius * 0.5f, 0.f, 0.f), DefenseWeight});
	TestTrue(TEXT("Two defenses in reach are a target"),
	         FreezeStrikeRules::TryPickStructureTarget(Structures, {}, Tuning, Target));
	TestTrue(TEXT("The strike is aimed between two defenses it can cover together"),
	         Target.Equals(DefenseLine + FVector(StrikeRadius * 0.25f, 0.f, 0.f), Tolerance));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFreezeStrikeSettingsDefaultsTest, "RTS.Enemy.FreezeStrike.SettingsDefaults",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FFreezeStrikeSettingsDefaultsTest::RunTest(const FString& Parameters)
{
	const UFreezeStrikeSettings* Settings = GetDefault<UFreezeStrikeSettings>();
	TestTrue(TEXT("The warning leaves time to drive out"), Settings->WarningSeconds >= 1.f);
	TestTrue(TEXT("The shell is not in the air longer than the warning"),
	         Settings->ShellFallSeconds <= Settings->WarningSeconds);
	TestTrue(TEXT("The strike has an area"), Settings->StrikeRadius > 0.f);
	// The ring is the whole warning: without a material the strike would land unannounced.
	TestFalse(TEXT("A warning ring stand-in is set"), Settings->WarningAreaMaterialFallback.IsNull());
	TestTrue(TEXT("The warning ring stand-in exists"),
	         FPackageName::DoesPackageExist(Settings->WarningAreaMaterialFallback.GetLongPackageName()));
	return true;
}

#endif
