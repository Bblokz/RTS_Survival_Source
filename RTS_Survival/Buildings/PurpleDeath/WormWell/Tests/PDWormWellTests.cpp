// Copyright (C) Bas Blokzijl - All rights reserved.
// The movement of the Worm Well, its tables and its Blueprint; none of it needs a map or a graphics card.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansionEnums.h"
#include "RTS_Survival/Buildings/PurpleDeath/WormWell/PDWormWellComponent.h"
#include "RTS_Survival/Game/GameState/CPPGameState.h"
#include "RTS_Survival/UnitData/BuildingExpansionData.h"
#include "RTS_Survival/Units/Ragdoll/Tests/RagdollTestWorld.h"

namespace PDWormWellTestsPrivate
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;
	constexpr double Frame = 1.0 / 60.0;
	const TCHAR* const WellClassPath = TEXT("/Game/RTS_Survival/Buildings/PurpleDeath/WormWell/BP_PD_WormWell.BP_PD_WormWell_C");

	/** The first row of the loop and of the sleep, and the seam of the loop, all show the well at rest. */
	bool GetIsRest(const double Row, const FPDChimneyMotionSettings& Settings)
	{
		constexpr double Near = 0.3;
		return Row <= Near || FMath::Abs(Row - Settings.LoopRows) <= Near;
	}

	/** Plays it and counts the steps that the eye would see as a jump. */
	int32 PlayAndCountJumps(FPDChimneyMotion& Motion, const FPDChimneyMotionSettings& Settings, const double Seconds)
	{
		int32 NumJumps = 0;
		for (double Time = 0.0; Time < Seconds; Time += Frame)
		{
			const FPDChimneyPose Before = Motion.GetPose();
			Motion.Advance(Frame, Settings);
			const FPDChimneyPose& After = Motion.GetPose();
			const double MostRows = Frame * Settings.RowsPerSecond * FMath::Max(Settings.WakeSpeed, Settings.DeathSpeed) + 1.0e-6;
			const bool bRunsOn = FMath::Abs(After.Row - Before.Row) <= MostRows;
			const bool bJoins = GetIsRest(Before.Row, Settings) && GetIsRest(After.Row, Settings);
			const bool bFades = After.LeavingShare > 0.99f && FMath::Abs(After.LeavingRow - Before.Row) <= MostRows;
			NumJumps += bRunsOn || bJoins || bFades ? 0 : 1;
		}
		return NumJumps;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDWormWellMotionTest, "RTS.PurpleDeath.WormWell.Motion", PDWormWellTestsPrivate::Flags)

bool FPDWormWellMotionTest::RunTest(const FString& Parameters)
{
	using namespace PDWormWellTestsPrivate;
	const FPDChimneyMotionSettings& Settings = GetDefault<UPDWormWellComponent>()->Settings;
	constexpr int32 NumStarts = 24;
	int32 NumJumps = 0;
	for (int32 Start = 0; Start < NumStarts; ++Start)
	{
		// Asleep, awake and dead from every part of the loop, also in the middle of a swallow.
		FPDChimneyMotion Motion;
		Motion.StartAt(static_cast<double>(Start) / NumStarts, Settings);
		NumJumps += PlayAndCountJumps(Motion, Settings, 20.0);
		TestEqual("It swallows", Motion.GetState(), EPDChimneyState::Swaying);
		Motion.SetAsleep(true);
		NumJumps += PlayAndCountJumps(Motion, Settings, 6.0);
		TestEqual("It sleeps", Motion.GetState(), EPDChimneyState::Asleep);
		TestEqual("On the last row", Motion.GetPose().Row, static_cast<double>(Settings.GetLastRow()), 1.0e-6);
		Motion.SetAsleep(false);
		NumJumps += PlayAndCountJumps(Motion, Settings, 5.0);
		TestEqual("It swallows again", Motion.GetState(), EPDChimneyState::Swaying);
		Motion.StartDeath();
		NumJumps += PlayAndCountJumps(Motion, Settings, 8.0);
		TestEqual("It dies", Motion.GetState(), EPDChimneyState::Dead);
	}
	TestEqual("Nothing jumps", NumJumps, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDWormWellTablesTest, "RTS.PurpleDeath.WormWell.Tables", PDWormWellTestsPrivate::Flags)

bool FPDWormWellTablesTest::RunTest(const FString& Parameters)
{
	const ACPPGameState* const Tables = GetMutableDefault<ACPPGameState>();
	const FBxpData Data = Tables->GetPlayerBxpData(EBuildingExpansionType::BTX_PD_WormWell, nullptr);
	TestTrue("It has health", Data.Health > 1000.f);
	TestTrue("It sees", Data.VisionRadius > 1000.f);
	TestEqual("It has a name", Global_GetBxpDisplayString(EBuildingExpansionType::BTX_PD_WormWell), FString("Worm Well"));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDWormWellBlueprintTest, "RTS.PurpleDeath.WormWell.Blueprint", PDWormWellTestsPrivate::Flags)

bool FPDWormWellBlueprintTest::RunTest(const FString& Parameters)
{
	using namespace PDWormWellTestsPrivate;
	UClass* const WellClass = LoadClass<ABuildingExpansion>(nullptr, WellClassPath);
	if (not TestNotNull("BP_PD_WormWell loads as a building", WellClass))
	{
		return false;
	}
	const RagdollTestWorld::FRagdollTestWorld TestWorld;
	// Without its BeginPlay, which needs a player and a game state; the construction script makes the parts.
	ABuildingExpansion* const Building = TestWorld.World->SpawnActorDeferred<ABuildingExpansion>(WellClass, FTransform::Identity);
	if (not TestNotNull("It spawns", Building))
	{
		return false;
	}
	Building->ExecuteConstruction(FTransform::Identity, nullptr, nullptr, true);
	UPDWormWellComponent* const Well = Building->FindComponentByClass<UPDWormWellComponent>();
	if (not TestNotNull("It has the well", Well))
	{
		return false;
	}
	TestTrue("Every sound is set", Well->GetHasEverySound());
	TestTrue("It leaves a husk", Well->GetHasHusk());
	TestEqual("One mesh moves", Well->FindMeshes(), 1);
	const FPDChimneyMotionSettings& Settings = Well->Settings;
	TestEqual("Rows of loop and sleep fit the textures", Settings.GetLastRow(), 120);
	constexpr int32 NumNecks = 3;
	TestEqual("Every neck swallows", Well->GetSwallows().Num(), NumNecks);
	const double LoopSeconds = Settings.LoopRows / Settings.RowsPerSecond;
	for (const FPDWormWellSwallow& Swallow : Well->GetSwallows())
	{
		TestTrue("Within the loop", Swallow.Seconds >= 0.f && Swallow.Seconds < LoopSeconds);
		TestTrue("At a mouth", Swallow.Mouth.Z > 200.f && Swallow.Mouth.Z < 450.f && Swallow.Mouth.Size2D() > 300.0);
	}
	Building->Destroy();
	return true;
}

#endif
