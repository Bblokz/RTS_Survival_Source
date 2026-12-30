// Copyright (C) Bas Blokzijl - All rights reserved.
// The clock of the Living Heart, its eggs, its death and its Blueprint; none of it needs a map or a graphics card.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Misc/AutomationTest.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansionEnums.h"
#include "RTS_Survival/Buildings/PurpleDeath/Heart/PDHeartComponent.h"
#include "RTS_Survival/Buildings/PurpleDeath/Heart/PDHeartBeat.h"
#include "RTS_Survival/Buildings/PurpleDeath/Heart/PDHeartBeatComponent.h"
#include "RTS_Survival/Game/GameState/CPPGameState.h"
#include "RTS_Survival/UnitData/BuildingExpansionData.h"
#include "RTS_Survival/Units/Ragdoll/Tests/RagdollTestWorld.h"

namespace PDHeartTestsPrivate
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;
	constexpr float Frame = 1.f / 60.f;
	const TCHAR* const HeartClassPath = TEXT("/Game/RTS_Survival/Buildings/PurpleDeath/Heart/BP_PD_Heart.BP_PD_Heart_C");

	/** @return How far the phase went on, over the seam at 1. */
	double GetStep(const float Before, const float After)
	{
		const double Step = static_cast<double>(After) - Before;
		return Step < -0.5 ? Step + 1.0 : Step;
	}

	/** Runs a beat for a while and keeps the largest step of phase and strength. */
	struct FRun
	{
		double LargestStep = 0.0;
		double SmallestStep = 1.0;
		float LargestStrengthStep = 0.f;
		float MostStrength = 0.f;
		int32 NumFore = 0;
		int32 NumMain = 0;

		void Go(FPDHeartBeat& Beat, const FPDHeartBeatSettings& Settings, const float Seconds, const float Health = 1.f,
		        const bool bAttacked = false)
		{
			for (float Time = 0.f; Time < Seconds; Time += Frame)
			{
				const FPDHeartPose Before = Beat.GetPose();
				const EPDHeartCue Cues = Beat.Advance(Frame, Settings, Health, bAttacked);
				const FPDHeartPose& After = Beat.GetPose();
				const double Step = GetStep(Before.Phase, After.Phase);
				LargestStep = FMath::Max(LargestStep, Step);
				SmallestStep = FMath::Min(SmallestStep, Step);
				LargestStrengthStep = FMath::Max(LargestStrengthStep, FMath::Abs(After.Strength - Before.Strength));
				MostStrength = FMath::Max(MostStrength, After.Strength);
				NumFore += EnumHasAnyFlags(Cues, EPDHeartCue::Fore) ? 1 : 0;
				NumMain += EnumHasAnyFlags(Cues, EPDHeartCue::Main) ? 1 : 0;
			}
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDHeartRateTest, "RTS.PurpleDeath.Heart.RateHasNoJump", PDHeartTestsPrivate::Flags)

bool FPDHeartRateTest::RunTest(const FString& Parameters)
{
	using namespace PDHeartTestsPrivate;
	const FPDHeartBeatSettings Settings;
	FPDHeartBeat Beat;
	FRun Warm;
	Warm.Go(Beat, Settings, 2.f);
	FRun Rest;
	Rest.Go(Beat, Settings, 60.f);
	TestTrue("45 main beats in a minute", FMath::Abs(Rest.NumMain - 45) <= 1);
	TestTrue("As many lubs as dubs", FMath::Abs(Rest.NumMain - Rest.NumFore) <= 1);
	// Changed in the middle of a beat, again and again, also to extremes.
	FRun Changing;
	for (const float Rate : {120.f, 20.f, 200.f, 45.f, 7.f, 0.f, 90.f, 0.f})
	{
		Beat.SetFixedRate(Rate);
		Changing.Go(Beat, Settings, 1.37f);
	}
	Changing.Go(Beat, Settings, 5.f, 1.f, true);
	Changing.Go(Beat, Settings, 5.f, 1.f, false);
	const double FastestStep = 200.0 / 60.0 * Frame;
	TestTrue("No step is larger than the fastest rate allows", Changing.LargestStep <= FastestStep + 1.0e-4);
	TestTrue("The phase never runs back", Changing.SmallestStep >= 0.0);
	Beat.SetFixedRate(0.f);
	FRun Attacked;
	Attacked.Go(Beat, Settings, 5.f, 1.f, true);
	TestEqual("Faster under attack", Beat.GetRate(), Settings.AttackedRate, 0.01f);
	Attacked.Go(Beat, Settings, 5.f, 1.f, false);
	TestEqual("Back to rest", Beat.GetRate(), Settings.RestRate, 0.01f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDHeartHardBeatTest, "RTS.PurpleDeath.Heart.HardBeat", PDHeartTestsPrivate::Flags)

bool FPDHeartHardBeatTest::RunTest(const FString& Parameters)
{
	using namespace PDHeartTestsPrivate;
	const FPDHeartBeatSettings Settings;
	FPDHeartBeat Beat;
	FRun Warm;
	Warm.Go(Beat, Settings, 4.f);
	TestTrue("A normal beat has size 1", Warm.MostStrength <= 1.001f);
	Beat.PlayHardBeat();
	FRun Hard;
	Hard.Go(Beat, Settings, 2.f);
	TestEqual("The hard beat reaches its size", Hard.MostStrength, Settings.HardBeatStrength, 0.02f);
	TestTrue("Its size comes gradually", Hard.LargestStrengthStep < 0.1f);
	TestTrue("The phase never runs back", Hard.SmallestStep >= 0.0);
	FRun After;
	After.Go(Beat, Settings, 1.5f);
	FRun Later;
	Later.Go(Beat, Settings, 6.f);
	TestTrue("Exactly one, then normal again", Later.MostStrength <= 1.01f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDHeartHurtTest, "RTS.PurpleDeath.Heart.UnevenWhenHurt", PDHeartTestsPrivate::Flags)

bool FPDHeartHurtTest::RunTest(const FString& Parameters)
{
	using namespace PDHeartTestsPrivate;
	const FPDHeartBeatSettings Settings;
	auto GetSpread = [&Settings](const float Health)
	{
		FPDHeartBeat Beat;
		TArray<float> Times;
		float Time = 0.f;
		for (; Time < 40.f; Time += Frame)
		{
			if (EnumHasAnyFlags(Beat.Advance(Frame, Settings, Health, false), EPDHeartCue::Main))
			{
				Times.Add(Time);
			}
		}
		float Shortest = BIG_NUMBER;
		float Longest = 0.f;
		for (int32 Index = 3; Index < Times.Num(); ++Index)
		{
			Shortest = FMath::Min(Shortest, Times[Index] - Times[Index - 1]);
			Longest = FMath::Max(Longest, Times[Index] - Times[Index - 1]);
		}
		return Longest - Shortest;
	};
	TestTrue("Even when healthy", GetSpread(1.f) < 0.05f);
	TestTrue("Uneven when badly hurt", GetSpread(0.2f) > 0.4f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDHeartDeathTest, "RTS.PurpleDeath.Heart.Death", PDHeartTestsPrivate::Flags)

bool FPDHeartDeathTest::RunTest(const FString& Parameters)
{
	using namespace PDHeartTestsPrivate;
	const FPDHeartBeatSettings Settings;
	FPDHeartBeat Beat;
	FRun Warm;
	Warm.Go(Beat, Settings, 3.f);
	const float PhaseAtDeath = Beat.GetPose().Phase;
	Beat.StartDeath();
	int32 NumSqueezes = 0;
	int32 NumSinks = 0;
	float LastSag = 0.f;
	bool bSagRunsBack = false;
	float ClenchAtHold = 0.f;
	const float Total = Settings.SqueezeSeconds + Settings.HoldSeconds + Settings.SinkSeconds;
	for (float Time = 0.f; Time < Total + 0.2f; Time += Frame)
	{
		TestFalse("Not down before its time", Beat.GetHasSunk(Settings) && Time < Total - 2.f * Frame);
		const EPDHeartCue Cues = Beat.Advance(Frame, Settings, 0.f, false);
		NumSqueezes += EnumHasAnyFlags(Cues, EPDHeartCue::Main) ? 1 : 0;
		NumSinks += EnumHasAnyFlags(Cues, EPDHeartCue::Sink) ? 1 : 0;
		bSagRunsBack = bSagRunsBack || Beat.GetPose().Sag < LastSag;
		LastSag = Beat.GetPose().Sag;
		ClenchAtHold = Time < Settings.SqueezeSeconds + 0.5f * Settings.HoldSeconds ? Beat.GetPose().Clench : ClenchAtHold;
	}
	TestEqual("The beat stands still", Beat.GetPose().Phase, PhaseAtDeath);
	TestEqual("One last squeeze", NumSqueezes, 1);
	TestEqual("It sinks once", NumSinks, 1);
	TestTrue("The squeeze is held", ClenchAtHold > 0.9f);
	TestFalse("It only sinks", bSagRunsBack);
	TestEqual("It ends as the husk", LastSag, 1.f);
	TestTrue("It is down", Beat.GetHasSunk(Settings));
	Beat.PlayHardBeat();
	Beat.Advance(Frame, Settings, 0.f, false);
	TestEqual("A dead heart does not beat", Beat.GetPose().Phase, PhaseAtDeath);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDHeartTablesTest, "RTS.PurpleDeath.Heart.Tables", PDHeartTestsPrivate::Flags)

bool FPDHeartTablesTest::RunTest(const FString& Parameters)
{
	const ACPPGameState* const Tables = GetMutableDefault<ACPPGameState>();
	const FBxpData Data = Tables->GetPlayerBxpData(EBuildingExpansionType::BTX_PD_Heart, nullptr);
	TestTrue("It has health", Data.Health > 1000.f);
	TestTrue("It sees", Data.VisionRadius > 1000.f);
	TestEqual("It has a name", Global_GetBxpDisplayString(EBuildingExpansionType::BTX_PD_Heart), FString("Living Heart"));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDHeartBlueprintTest, "RTS.PurpleDeath.Heart.Blueprint", PDHeartTestsPrivate::Flags)

bool FPDHeartBlueprintTest::RunTest(const FString& Parameters)
{
	using namespace PDHeartTestsPrivate;
	UClass* const HeartClass = LoadClass<ABuildingExpansion>(nullptr, HeartClassPath);
	if (not TestNotNull("BP_PD_Heart loads as a building", HeartClass))
	{
		return false;
	}
	const RagdollTestWorld::FRagdollTestWorld TestWorld;
	// Without its BeginPlay: that needs a player, a game state and the fog of war. The Blueprint's parts are there after
	// the construction script, so the test runs that by itself.
	ABuildingExpansion* const Building = TestWorld.World->SpawnActorDeferred<ABuildingExpansion>(HeartClass, FTransform::Identity);
	if (not TestNotNull("It spawns", Building))
	{
		return false;
	}
	Building->ExecuteConstruction(FTransform::Identity, nullptr, nullptr, true);
	UPDHeartComponent* const Heart = Building->FindComponentByClass<UPDHeartComponent>();
	if (not TestNotNull("It has the heart", Heart))
	{
		return false;
	}
	TestTrue("Every sound is set", Heart->ForeSound && Heart->MainSound && Heart->OpenSound && Heart->LastSqueezeSound && Heart->SinkSound);
	TestTrue("It leaves a husk", Heart->GetHasHusk());
	Heart->FindMeshes();
	TestEqual("It has three eggs", Heart->GetEggs().Num(), UPDHeartComponent::MaxEggs);
	for (const TObjectPtr<UStaticMeshComponent>& Egg : Heart->GetEggs())
	{
		TestTrue("Every egg has a mesh", Egg && Egg->GetStaticMesh());
	}
	for (const int32 Wanted : {0, 1, 2, 3, 7, -2})
	{
		Heart->SetEggCount(Wanted);
		const int32 Expected = FMath::Clamp(Wanted, 0, UPDHeartComponent::MaxEggs);
		int32 NumShown = 0;
		for (const TObjectPtr<UStaticMeshComponent>& Egg : Heart->GetEggs())
		{
			NumShown += Egg->GetVisibleFlag() ? 1 : 0;
		}
		TestEqual(FString::Printf(TEXT("Eggs shown when %d are asked"), Wanted), NumShown, Expected);
		TestEqual("It remembers them", Heart->GetEggCount(), Expected);
	}
	Building->Destroy();
	return true;
}

#endif
