// Copyright (C) Bas Blokzijl - All rights reserved.
// The movement of the Cloud Chimney, its tables and its Blueprint; none of it needs a map or a graphics card.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Misc/AutomationTest.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansionEnums.h"
#include "RTS_Survival/Buildings/PurpleDeath/CloudChimney/PDCloudChimneyComponent.h"
#include "RTS_Survival/Game/GameState/CPPGameState.h"
#include "RTS_Survival/UnitData/BuildingExpansionData.h"
#include "RTS_Survival/Units/Ragdoll/Tests/RagdollTestWorld.h"

namespace PDChimneyTestsPrivate
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;
	constexpr double Frame = 1.0 / 60.0;
	const TCHAR* const ChimneyClassPath = TEXT("/Game/RTS_Survival/Buildings/PurpleDeath/CloudChimney/BP_PD_CloudChimney.BP_PD_CloudChimney_C");

	/** @return Rows to the nearest one with the pose at rest: the first of the loop, both ends of the release, the first of the sleep. */
	double GetRowsToRest(const double Row, const FPDChimneyMotionSettings& Settings)
	{
		double Nearest = Settings.GetLastRow();
		for (const int32 Rest : {0, Settings.LoopRows, Settings.GetSleepStart() - 1, Settings.GetSleepStart()})
		{
			Nearest = FMath::Min(Nearest, FMath::Abs(Row - Rest));
		}
		return Nearest;
	}

	/** Plays and counts every step that the eye would see as a jump. */
	struct FRun
	{
		int32 NumJumps = 0;
		int32 NumReleases = 0;

		void Step(FPDChimneyMotion& Motion, const FPDChimneyMotionSettings& Settings, const double DeltaTime = Frame)
		{
			const FPDChimneyPose Before = Motion.GetPose();
			const EPDChimneyState OldState = Motion.GetState();
			Motion.Advance(DeltaTime, Settings);
			const FPDChimneyPose& After = Motion.GetPose();
			NumReleases += Motion.GetState() == EPDChimneyState::Releasing && OldState != EPDChimneyState::Releasing ? 1 : 0;
			const double MostRows = DeltaTime * Settings.RowsPerSecond * FMath::Max(Settings.WakeSpeed, Settings.DeathSpeed) + 1.0e-6;
			const auto RunsOn = [&](const double From, const double To)
			{
				// Rows at rest all look alike, so the way may lead in at one and out at another, as at the end of the loop.
				// The motion itself takes 0.05 rows beside the start for the start.
				constexpr double SameRows = 0.05;
				return FMath::Abs(To - From) <= MostRows
					|| GetRowsToRest(From, Settings) + GetRowsToRest(To, Settings) <= MostRows + SameRows;
			};
			// A cut is hidden only when the old clip runs on below it and only this one step of the fade has passed.
			const float FirstShare = static_cast<float>(FMath::SmoothStep(0.0, 1.0, 1.0 - DeltaTime / Settings.FadeSeconds));
			const bool bFades = Before.LeavingShare <= 0.f && After.LeavingShare >= FirstShare - 1.0e-4f
				&& RunsOn(Before.Row, After.LeavingRow);
			NumJumps += RunsOn(Before.Row, After.Row) || bFades ? 0 : 1;
			const float MostShare = static_cast<float>(2.0 * DeltaTime / Settings.FadeSeconds);
			NumJumps += Before.LeavingShare - After.LeavingShare > MostShare ? 1 : 0;
		}

		void Go(FPDChimneyMotion& Motion, const FPDChimneyMotionSettings& Settings, const double Seconds)
		{
			for (double Time = 0.0; Time < Seconds; Time += Frame)
			{
				Step(Motion, Settings);
			}
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDChimneyStatesTest, "RTS.PurpleDeath.CloudChimney.States", PDChimneyTestsPrivate::Flags)

bool FPDChimneyStatesTest::RunTest(const FString& Parameters)
{
	using namespace PDChimneyTestsPrivate;
	const FPDChimneyMotionSettings Settings;
	FPDChimneyMotion Motion;
	FRun Run;
	Motion.StartAt(0.4, Settings);
	Run.Go(Motion, Settings, 3.0);
	TestEqual("It sways", Motion.GetState(), EPDChimneyState::Swaying);
	Motion.Release();
	Run.Go(Motion, Settings, 1.0);
	TestEqual("It releases", Motion.GetState(), EPDChimneyState::Releasing);
	Run.Go(Motion, Settings, 5.0);
	TestEqual("It sways again", Motion.GetState(), EPDChimneyState::Swaying);
	TestEqual("It released once", Run.NumReleases, 1);
	Motion.SetAsleep(true);
	Run.Go(Motion, Settings, 6.0);
	TestEqual("It sleeps", Motion.GetState(), EPDChimneyState::Asleep);
	TestEqual("On the last row", Motion.GetPose().Row, static_cast<double>(Settings.GetLastRow()), 1.0e-6);
	Motion.Release();
	Run.Go(Motion, Settings, 2.0);
	TestEqual("Asleep it does not release", Run.NumReleases, 1);
	Motion.SetAsleep(false);
	Run.Go(Motion, Settings, 3.0);
	TestEqual("It wakes and then does what was asked", Run.NumReleases, 2);
	Run.Go(Motion, Settings, 1.0);
	Motion.StartDeath();
	Run.Go(Motion, Settings, 6.0);
	TestEqual("It is dead", Motion.GetState(), EPDChimneyState::Dead);
	TestEqual("It is grey", Motion.GetPose().Wither, 1.f);
	Motion.SetAsleep(false);
	Motion.Release();
	Run.Go(Motion, Settings, 6.0);
	TestEqual("The dead do not wake", Motion.GetState(), EPDChimneyState::Dead);
	TestEqual("Nothing jumped", Run.NumJumps, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDChimneyNoJumpTest, "RTS.PurpleDeath.CloudChimney.NothingJumps", PDChimneyTestsPrivate::Flags)

bool FPDChimneyNoJumpTest::RunTest(const FString& Parameters)
{
	using namespace PDChimneyTestsPrivate;
	const FPDChimneyMotionSettings Settings;
	constexpr int32 NumSeeds = 60;
	constexpr int32 NumSteps = 4000;
	int32 NumJumps = 0;
	int32 NumAlive = 0;
	for (int32 Seed = 0; Seed < NumSeeds; ++Seed)
	{
		// Every wish at any moment, also in the middle of another one, and uneven frames.
		FRandomStream Random(Seed);
		FPDChimneyMotion Motion;
		Motion.StartAt(Random.FRand(), Settings);
		FRun Run;
		for (int32 Step = 0; Step < NumSteps; ++Step)
		{
			const float Chance = Random.FRand();
			if (Chance < 0.004f)
			{
				Motion.Release();
			}
			else if (Chance < 0.012f)
			{
				Motion.SetAsleep(Random.FRand() < 0.5f);
			}
			Run.Step(Motion, Settings, Random.FRandRange(0.004, 0.05));
		}
		Motion.StartDeath();
		Run.Go(Motion, Settings, 8.0);
		NumJumps += Run.NumJumps;
		NumAlive += Motion.GetState() == EPDChimneyState::Dead ? 0 : 1;
	}
	TestEqual("Nothing jumps", NumJumps, 0);
	TestEqual("All of them can die", NumAlive, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDChimneyTablesTest, "RTS.PurpleDeath.CloudChimney.Tables", PDChimneyTestsPrivate::Flags)

bool FPDChimneyTablesTest::RunTest(const FString& Parameters)
{
	const ACPPGameState* const Tables = GetMutableDefault<ACPPGameState>();
	const FBxpData Data = Tables->GetPlayerBxpData(EBuildingExpansionType::BTX_PD_CloudChimney, nullptr);
	TestTrue("It has health", Data.Health > 1000.f);
	TestTrue("It sees", Data.VisionRadius > 1000.f);
	TestEqual("It has a name", Global_GetBxpDisplayString(EBuildingExpansionType::BTX_PD_CloudChimney), FString("Cloud Chimney"));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDChimneyBlueprintTest, "RTS.PurpleDeath.CloudChimney.Blueprint", PDChimneyTestsPrivate::Flags)

bool FPDChimneyBlueprintTest::RunTest(const FString& Parameters)
{
	using namespace PDChimneyTestsPrivate;
	UClass* const ChimneyClass = LoadClass<ABuildingExpansion>(nullptr, ChimneyClassPath);
	if (not TestNotNull("BP_PD_CloudChimney loads as a building", ChimneyClass))
	{
		return false;
	}
	const RagdollTestWorld::FRagdollTestWorld TestWorld;
	// Without its BeginPlay, which needs a player and a game state; the construction script makes the parts.
	ABuildingExpansion* const Building = TestWorld.World->SpawnActorDeferred<ABuildingExpansion>(ChimneyClass, FTransform::Identity);
	if (not TestNotNull("It spawns", Building))
	{
		return false;
	}
	Building->ExecuteConstruction(FTransform::Identity, nullptr, nullptr, true);
	UPDCloudChimneyComponent* const Chimney = Building->FindComponentByClass<UPDCloudChimneyComponent>();
	if (not TestNotNull("It has the chimney", Chimney))
	{
		return false;
	}
	TestTrue("Every sound and effect is set", Chimney->GetHasEverySoundAndEffect());
	TestTrue("It leaves a husk", Chimney->GetHasHusk());
	TestEqual("One mesh moves", Chimney->FindMeshes(), 1);
	// Every crown breathes in a loop and blows in a release.
	constexpr int32 NumCrowns = 7;
	const FPDChimneyMotionSettings& Settings = Chimney->Settings;
	const double LoopSeconds = Settings.LoopRows / Settings.RowsPerSecond;
	const double ReleaseSeconds = (Settings.ReleaseRows - 1) / Settings.RowsPerSecond;
	for (const EPDChimneyClip Clip : {EPDChimneyClip::Loop, EPDChimneyClip::Release})
	{
		FPDChimneyPlayed Whole;
		Whole.Clip = Clip;
		Whole.To = Clip == EPDChimneyClip::Loop ? LoopSeconds : ReleaseSeconds;
		int32 NumPassed = 0;
		for (const FPDChimneyPuff& Puff : Chimney->GetPuffs())
		{
			NumPassed += Whole.GetPasses(Puff, LoopSeconds) ? 1 : 0;
			TestTrue("A cloud leaves at a crown", Puff.Place.Z > 400.f && Puff.Place.Z < 1400.f && Puff.Up.Z > 0.3f);
		}
		TestEqual("Clouds in one clip", NumPassed, NumCrowns);
	}
	Building->Destroy();
	return true;
}

#endif
