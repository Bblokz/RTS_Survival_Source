// Copyright (C) Bas Blokzijl - All rights reserved.
// The movement and the alarm of the Nerve Knot, its tables and its Blueprint; none of it needs a map or a graphics card.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Components/StaticMeshComponent.h"
#include "Misc/AutomationTest.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansionEnums.h"
#include "RTS_Survival/Buildings/PurpleDeath/NerveKnot/PDNerveKnotComponent.h"
#include "RTS_Survival/Game/GameState/CPPGameState.h"
#include "RTS_Survival/UnitData/BuildingExpansionData.h"
#include "RTS_Survival/Units/Ragdoll/Tests/RagdollTestWorld.h"

namespace PDKnotTestsPrivate
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;
	constexpr double Frame = 1.0 / 60.0;
	const TCHAR* const KnotClassPath = TEXT("/Game/RTS_Survival/Buildings/PurpleDeath/NerveKnot/BP_PD_NerveKnot.BP_PD_NerveKnot_C");

	/** @return Rows between two moments, by the shortest way; rows of one pose count as the same one. */
	double GetRowsBetween(const double From, const double To, const FPDKnotMotionSettings& Settings)
	{
		const double Direct = FMath::Abs(To - From);
		const double Starts[] = {0.0, static_cast<double>(Settings.ListenRows - 1), static_cast<double>(Settings.GetSleepStart())};
		const double Rounds[] = {static_cast<double>(Settings.ListenRows), static_cast<double>(Settings.GetSleepStart() - 1)};
		const auto ToNearest = [](const double Row, const TConstArrayView<double> SamePose)
		{
			double Nearest = MAX_dbl;
			for (const double Pose : SamePose)
			{
				Nearest = FMath::Min(Nearest, FMath::Abs(Row - Pose));
			}
			return Nearest;
		};
		return FMath::Min3(Direct, ToNearest(From, Starts) + ToNearest(To, Starts), ToNearest(From, Rounds) + ToNearest(To, Rounds));
	}

	/** Plays and counts every step that the eye would see as a jump. */
	struct FRun
	{
		int32 NumJumps = 0;

		void Step(FPDKnotMotion& Motion, const FPDKnotMotionSettings& Settings, const double DeltaTime = Frame)
		{
			const FPDKnotPose Before = Motion.GetPose();
			const FPDKnotAlarm OldAlarm = Motion.GetAlarm();
			Motion.Advance(DeltaTime, Settings);
			const FPDKnotPose& After = Motion.GetPose();
			// The motion itself takes 0.05 rows beside the start for the start.
			constexpr double SameRows = 0.05;
			const double MostRows = DeltaTime * Settings.RowsPerSecond * FMath::Max(Settings.WakeSpeed, Settings.DeathSpeed) + SameRows + 1.0e-6;
			const bool bRunsOn = GetRowsBetween(Before.Row, After.Row, Settings) <= MostRows;
			// Four times as fast when it dies; a smooth step is at most 1.5 times as steep as a straight one.
			const float MostShare = static_cast<float>(6.0 * DeltaTime / Settings.FadeSeconds) + 1.0e-4f;
			const bool bFades = Before.LeavingShare <= 0.f && After.LeavingShare >= 1.f - MostShare
				&& GetRowsBetween(Before.Row, After.LeavingRow, Settings) <= MostRows;
			NumJumps += bRunsOn || bFades ? 0 : 1;
			NumJumps += Before.LeavingShare - After.LeavingShare > MostShare ? 1 : 0;
			CountAlarmJumps(OldAlarm, Motion.GetAlarm(), Settings, DeltaTime);
		}

		void CountAlarmJumps(const FPDKnotAlarm& Before, const FPDKnotAlarm& After, const FPDKnotMotionSettings& Settings, const double DeltaTime)
		{
			if (Before.GetIsActive() && not After.GetIsActive())
			{
				// By then the last feeler (1.3 s later than the cords, falling for 1.6 s) hangs as before.
				NumJumps += Before.GetFall() + DeltaTime < 2.9 ? 1 : 0;
				return;
			}
			if (not Before.GetIsActive())
			{
				return;
			}
			const double Turn = FMath::Abs(FMath::FindDeltaAngleRadians(Before.GetAngle(), After.GetAngle()));
			NumJumps += Turn > FMath::DegreesToRadians(Settings.AlarmTurnDegreesPerSecond) * DeltaTime + 1.0e-6 ? 1 : 0;
			NumJumps += FMath::Abs(After.GetFall() - Before.GetFall()) > 2.0 * DeltaTime + 1.0e-6 ? 1 : 0;
			// Going back is allowed only by whole runs of the light, and long after everything has risen.
			const double Rise = After.GetRise() - Before.GetRise();
			const bool bWholeRuns = FMath::IsNearlyEqual(Rise, DeltaTime - 20.0, 1.0e-6) && After.GetRise() > 10.0;
			NumJumps += FMath::IsNearlyEqual(Rise, DeltaTime, 1.0e-6) || bWholeRuns ? 0 : 1;
		}

		void Go(FPDKnotMotion& Motion, const FPDKnotMotionSettings& Settings, const double Seconds)
		{
			for (double Time = 0.0; Time < Seconds; Time += Frame)
			{
				Step(Motion, Settings);
			}
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDKnotStatesTest, "RTS.PurpleDeath.NerveKnot.States", PDKnotTestsPrivate::Flags)

bool FPDKnotStatesTest::RunTest(const FString& Parameters)
{
	using namespace PDKnotTestsPrivate;
	const FPDKnotMotionSettings Settings;
	FPDKnotMotion Motion;
	FRun Run;
	Motion.StartAt(0.4, Settings);
	Run.Go(Motion, Settings, 20.0);
	TestEqual("It listens", Motion.GetState(), EPDKnotState::Listening);
	Motion.SetResearching(true);
	Run.Go(Motion, Settings, 12.0);
	TestEqual("It researches", Motion.GetState(), EPDKnotState::Researching);
	TestTrue("In the rows of that clip", Motion.GetPose().Row >= Settings.ListenRows && Motion.GetPose().Row < Settings.GetSleepStart());
	Motion.SetAsleep(true);
	Run.Go(Motion, Settings, 7.0);
	TestEqual("It sleeps", Motion.GetState(), EPDKnotState::Asleep);
	TestEqual("On the last row", Motion.GetPose().Row, static_cast<double>(Settings.GetLastRow()), 1.0e-6);
	Motion.SetAsleep(false);
	Run.Go(Motion, Settings, 5.0);
	TestEqual("It wakes and goes on with its research", Motion.GetState(), EPDKnotState::Researching);
	Motion.StartDeath();
	Run.Go(Motion, Settings, 8.0);
	TestEqual("It is dead", Motion.GetState(), EPDKnotState::Dead);
	TestEqual("It is grey", Motion.GetPose().Wither, 1.f);
	Motion.SetAsleep(false);
	Run.Go(Motion, Settings, 6.0);
	TestEqual("The dead do not wake", Motion.GetState(), EPDKnotState::Dead);
	TestEqual("Nothing jumped", Run.NumJumps, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDKnotAlarmTest, "RTS.PurpleDeath.NerveKnot.Alarm", PDKnotTestsPrivate::Flags)

bool FPDKnotAlarmTest::RunTest(const FString& Parameters)
{
	using namespace PDKnotTestsPrivate;
	const FPDKnotMotionSettings Settings;
	FPDKnotMotion Motion;
	FRun Run;
	TestTrue("The first enemy starts an alarm", Motion.FeelEnemy(3.0));
	TestFalse("The same one does not start another", Motion.FeelEnemy(3.0));
	Run.Go(Motion, Settings, 2.0);
	TestEqual("It points there", Motion.GetAlarm().GetAngle(), 3.0, 1.0e-6);
	// From 3.0 to -3.0 is a small step over the back, not a whole turn.
	Motion.FeelEnemy(-3.0);
	Run.Go(Motion, Settings, 0.3);
	TestEqual("It follows by the shortest way", Motion.GetAlarm().GetAngle(), -3.0, 1.0e-6);
	for (int32 Second = 0; Second < 60; ++Second)
	{
		Motion.FeelEnemy(-3.0);
		Run.Go(Motion, Settings, 1.0);
	}
	TestTrue("It holds as long as the enemy is felt", Motion.GetAlarm().GetIsActive() && Motion.GetAlarm().GetFall() == 0.0);
	Run.Go(Motion, Settings, Settings.AlarmHoldSeconds);
	TestTrue("Then it dies away", Motion.GetAlarm().GetFall() > 0.0);
	Run.Go(Motion, Settings, 4.0);
	TestFalse("And is over", Motion.GetAlarm().GetIsActive());
	TestTrue("The material is told so", Motion.GetAlarm().AsVector() == FVector4(ForceInitToZero));
	Motion.FeelEnemy(1.0);
	Run.Go(Motion, Settings, 1.0);
	Motion.SetAsleep(true);
	Run.Go(Motion, Settings, 7.0);
	TestFalse("Sleep ends an alarm", Motion.GetAlarm().GetIsActive());
	TestFalse("Asleep it feels nothing", Motion.FeelEnemy(1.0));
	TestEqual("Nothing jumped", Run.NumJumps, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDKnotNoJumpTest, "RTS.PurpleDeath.NerveKnot.NothingJumps", PDKnotTestsPrivate::Flags)

bool FPDKnotNoJumpTest::RunTest(const FString& Parameters)
{
	using namespace PDKnotTestsPrivate;
	const FPDKnotMotionSettings Settings;
	constexpr int32 NumSeeds = 60;
	constexpr int32 NumSteps = 4000;
	int32 NumJumps = 0;
	int32 NumAlive = 0;
	for (int32 Seed = 0; Seed < NumSeeds; ++Seed)
	{
		// Every wish at any moment, also in the middle of another one, and uneven frames.
		FRandomStream Random(Seed);
		FPDKnotMotion Motion;
		Motion.StartAt(Random.FRand(), Settings);
		FRun Run;
		for (int32 Step = 0; Step < NumSteps; ++Step)
		{
			const float Chance = Random.FRand();
			if (Chance < 0.004f)
			{
				Motion.SetResearching(Random.FRand() < 0.5f);
			}
			else if (Chance < 0.010f)
			{
				Motion.SetAsleep(Random.FRand() < 0.4f);
			}
			else if (Chance < 0.03f)
			{
				Motion.FeelEnemy(Random.FRandRange(-PI, PI));
			}
			Run.Step(Motion, Settings, Random.FRandRange(0.004, 0.05));
		}
		Motion.StartDeath();
		Run.Go(Motion, Settings, 9.0);
		NumJumps += Run.NumJumps;
		NumAlive += Motion.GetState() == EPDKnotState::Dead ? 0 : 1;
	}
	TestEqual("Nothing jumps", NumJumps, 0);
	TestEqual("All of them can die", NumAlive, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDKnotTablesTest, "RTS.PurpleDeath.NerveKnot.Tables", PDKnotTestsPrivate::Flags)

bool FPDKnotTablesTest::RunTest(const FString& Parameters)
{
	const ACPPGameState* const Tables = GetMutableDefault<ACPPGameState>();
	const FBxpData Data = Tables->GetPlayerBxpData(EBuildingExpansionType::BTX_PD_NerveKnot, nullptr);
	TestTrue("It has health", Data.Health > 1000.f);
	TestTrue("It sees", Data.VisionRadius > 1000.f);
	TestEqual("It has a name", Global_GetBxpDisplayString(EBuildingExpansionType::BTX_PD_NerveKnot), FString("Nerve Knot"));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDKnotBlueprintTest, "RTS.PurpleDeath.NerveKnot.Blueprint", PDKnotTestsPrivate::Flags)

bool FPDKnotBlueprintTest::RunTest(const FString& Parameters)
{
	using namespace PDKnotTestsPrivate;
	UClass* const KnotClass = LoadClass<ABuildingExpansion>(nullptr, KnotClassPath);
	if (not TestNotNull("BP_PD_NerveKnot loads as a building", KnotClass))
	{
		return false;
	}
	const RagdollTestWorld::FRagdollTestWorld TestWorld;
	// Without its BeginPlay, which needs a player and a game state; the construction script makes the parts.
	ABuildingExpansion* const Building = TestWorld.World->SpawnActorDeferred<ABuildingExpansion>(KnotClass, FTransform::Identity);
	if (not TestNotNull("It spawns", Building))
	{
		return false;
	}
	Building->ExecuteConstruction(FTransform::Identity, nullptr, nullptr, true);
	UPDNerveKnotComponent* const Knot = Building->FindComponentByClass<UPDNerveKnotComponent>();
	if (not TestNotNull("It has the knot", Knot))
	{
		return false;
	}
	TestTrue("Every sound is set", Knot->GetHasEverySound());
	TestTrue("It leaves a husk", Knot->GetHasHusk());
	TestEqual("One mesh moves", Knot->FindMeshes(), 1);
	TestEqual("It turns three times in a loop", Knot->GetNumTurns(), 3);
	Knot->FeelEnemy(FVector(0.f, 900.f, 0.f));
	TestEqual("It feels an enemy on its right", Knot->GetMotion().GetAlarm().GetAngle(), UE_DOUBLE_HALF_PI, 1.0e-6);
	Building->Destroy();
	return true;
}

#endif
