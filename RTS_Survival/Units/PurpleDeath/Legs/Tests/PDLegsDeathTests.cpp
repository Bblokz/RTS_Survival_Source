// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "PDLegsTestCreature.h"
#include "PDLegsTestDeath.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDLegsDeathTest, "RTS.PurpleDeath.Legs.Deaths",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPDLegsDeathTest::RunTest(const FString& Parameters)
{
	constexpr uint32 NumSeeds = 12;
	for (const FPDTestCreature& Creature : FPDTestCreature::MakeAll())
	{
		FPDLegRig Rig;
		FString Problem;
		Rig.Read(Creature.MakeBones(), Problem);
		TSet<int32> Headings;
		int32 NumTwitching = 0;
		double Slowest = 0.0;
		double Quickest = MAX_dbl;
		for (uint32 Seed = 1; Seed <= NumSeeds; ++Seed)
		{
			FPDTestDeath Death;
			Death.Seed = Seed;
			Death.Speed = Seed % 2 == 0 ? 0.6 * Creature.Speed : 0.0;
			Death.FrameSeconds = Seed % 3 == 0 ? 1.0 / 20.0 : (Seed % 3 == 1 ? 1.0 / 60.0 : 1.0 / 144.0);
			Death.bIsSquad = Seed % 4 == 1;
			const FPDTestDeathResult Result = WatchTestDeath(Rig, Death);
			CheckTestDeath(*this, FString::Printf(TEXT("%s, seed %d"), Creature.Name, Seed), Death, Result);
			Headings.Add(FMath::RoundToInt32(FMath::RadiansToDegrees(FMath::Atan2(Result.FallsTo.Y, Result.FallsTo.X)) / 45.0));
			NumTwitching += Result.LateTwitch > 0.9 ? 1 : 0;
			Slowest = FMath::Max(Slowest, Result.SecondsToLie);
			Quickest = FMath::Min(Quickest, Result.SecondsToLie);
		}
		AddInfo(FString::Printf(TEXT("%s: lies after %.2f to %.2f s, %d of %d twitch late, %d directions"),
			Creature.Name, Quickest, Slowest, NumTwitching, NumSeeds, Headings.Num()));
		TestTrue(FString(Creature.Name) + TEXT(": they fall to different sides"), Headings.Num() >= 3);
		TestTrue(FString(Creature.Name) + TEXT(": some twitch once more"), NumTwitching >= 3);
		TestTrue(FString(Creature.Name) + TEXT(": it staggers before it lies"), Quickest > 0.5);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDLegsDeathSideTest, "RTS.PurpleDeath.Legs.DeathFallsTheRightWay",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPDLegsDeathSideTest::RunTest(const FString& Parameters)
{
	FPDLegRig Rig;
	FString Problem;
	Rig.Read(FPDTestCreature::MakeQuillWalker().MakeBones(), Problem);
	double WorstPush = 1.0;
	double WorstLoad = 0.0;
	for (uint32 Seed = 1; Seed <= 16; ++Seed)
	{
		const double Heading = Seed * 0.7;
		const FVector Direction(FMath::Cos(Heading), FMath::Sin(Heading), 0.0);
		FPDTestDeath Pushed;
		Pushed.Seed = Seed;
		Pushed.Push = Direction * 3.0;
		WorstPush = FMath::Min(WorstPush, FVector::DotProduct(WatchTestDeath(Rig, Pushed).FallsTo, Direction));
		FPDTestDeath Loaded;
		Loaded.Seed = Seed;
		Loaded.Load.Add({Rig.HipCentre + Direction * (0.5 * Rig.Size) + FVector(0.0, 0.0, 1.2 * Rig.Size), 0.08 * Rig.Size});
		WorstLoad = FMath::Max(WorstLoad, FMath::Abs(FVector::DotProduct(WatchTestDeath(Rig, Loaded).FallsTo, Direction)));
	}
	TestTrue(FString::Printf(TEXT("a hit throws it over to the other side (%.2f)"), WorstPush), WorstPush > 0.6);
	TestTrue(FString::Printf(TEXT("it falls beside the quill on its back and not onto it (%.2f)"), WorstLoad), WorstLoad < 0.45);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDLegsBellyDeathTest, "RTS.PurpleDeath.Legs.DeathWithoutLegs",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPDLegsBellyDeathTest::RunTest(const FString& Parameters)
{
	constexpr double FrameSeconds = 1.0 / 60.0;
	FPDLegRig Rig;
	FString Problem;
	Rig.Read(FPDTestCreature::MakeRamBones(), Problem);
	for (uint32 Seed = 1; Seed <= 6; ++Seed)
	{
		FPDLegsSolver Solver;
		Solver.Init(Rig, FPDLegsTuning(), Seed);
		Solver.Restart(FTransform::Identity);
		Solver.Update(FTransform::Identity, 0.0);
		Solver.StartDeath(false);
		double Highest = 0.0;
		double FastestTurn = 0.0;
		FQuat LastTurn = Solver.GetBodyPose().Rotation;
		for (double Time = 0.0; Time < 4.0; Time += FrameSeconds)
		{
			Solver.Update(FTransform::Identity, FrameSeconds);
			Highest = FMath::Max(Highest, Solver.GetBodyPose().Offset.Z);
			FastestTurn = FMath::Max(FastestTurn, LastTurn.AngularDistance(Solver.GetBodyPose().Rotation) / FrameSeconds);
			LastTurn = Solver.GetBodyPose().Rotation;
		}
		const FQuat& Turn = Solver.GetBodyPose().Rotation;
		const double Heel = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(Turn.RotateVector(FVector::UpVector).Z, -1.0, 1.0)));
		TestTrue(FString::Printf(TEXT("it rears up once more (%.1f cm)"), Highest), Highest > 0.03 * Rig.Size);
		TestTrue(FString::Printf(TEXT("it lies on its belly, heeled over a little (%.0f degrees)"), Heel), Heel > 12.0 && Heel < 32.0);
		TestTrue(TEXT("it lies lower than it crawled"), Solver.GetBodyPose().Offset.Z < 0.0);
		TestTrue(FString::Printf(TEXT("it never turns at once (%.1f rad/s)"), FastestTurn), FastestTurn < 4.0);
		TestTrue(TEXT("its jaws fall open"), Solver.GetFringe().GetJawOpening() > 0.5);
		for (const FPDFringeHair& Hair : Rig.Fringe)
		{
			const int32 Index = static_cast<int32>(&Hair - &Rig.Fringe[0]);
			const FVector Hanging = Solver.GetFringe().GetHairTurns()[Index].RotateVector(FVector(0.0, 0.0, -Hair.Length));
			const double Tip = Solver.GetBodyPose().ToComponent(Hair.RestLocation + Hanging).Z;
			TestTrue(FString::Printf(TEXT("no hair of its fringe sticks far into the ground (%.0f cm)"), Tip), Tip > -0.3 * Hair.Length);
		}
	}
	return true;
}

#endif
