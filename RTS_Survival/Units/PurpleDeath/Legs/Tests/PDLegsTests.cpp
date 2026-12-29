// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "HAL/PlatformTime.h"
#include "Misc/AutomationTest.h"
#include "PDLegsTestCreature.h"

namespace PDLegsTestPrivate
{
	constexpr int32 NumSeeds = 4;
	constexpr double LargestMiss = 1.0;
	constexpr double FrameSeconds = 1.0 / 60.0;

	FPDLegRig MakeRig(FAutomationTestBase& Test, const FPDTestCreature& Creature)
	{
		FPDLegRig Rig;
		FString Problem;
		Rig.Read(Creature.MakeBones(), Problem);
		Test.TestTrue(TEXT("the skeleton is read without a problem"), Problem.IsEmpty());
		return Rig;
	}

	/** Runs a solver on flat ground at one place for a while. */
	void Stand(FPDLegsSolver& Solver, const FTransform& Place, const double Seconds, const TFunction<void()>& OnFrame = [] {})
	{
		for (double Time = 0.0; Time < Seconds; Time += FrameSeconds)
		{
			const bool bRestarts = Solver.GetHasToRestart(Place, FrameSeconds);
			if (bRestarts)
			{
				Solver.Restart(Place);
			}
			Solver.Update(Place, bRestarts ? 0.0 : FrameSeconds);
			OnFrame();
		}
	}

	double GetMeanClawRadius(const FPDLegsSolver& Solver)
	{
		double Sum = 0.0;
		for (const FPDFoot& Foot : Solver.GetFeet())
		{
			Sum += (Foot.Position - Solver.GetMotion().Location).Size2D() / Solver.GetFeet().Num();
		}
		return Sum;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDLegsWalkTest, "RTS.PurpleDeath.Legs.Walk",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPDLegsWalkTest::RunTest(const FString& Parameters)
{
	using namespace PDLegsTestPrivate;
	for (const FPDTestCreature& Creature : FPDTestCreature::MakeAll())
	{
		const FPDLegRig Rig = MakeRig(*this, Creature);
		TestEqual(TEXT("all legs are found"), Rig.Legs.Num(), Creature.LegAzimuths.Num());
		for (const FPDTestCourse& Course : FPDTestCourse::MakeAll(Creature))
		{
			// A jump shows at a high frame rate, a step that is too long for the maths at a low one.
			for (const double FramesPerSecond : {240.0, 60.0, 18.0})
			{
				FPDTestResult Result;
				for (uint32 Seed = 1; Seed <= NumSeeds; ++Seed)
				{
					Result.Merge(WalkTestCourse(Rig, Course, 1.0 / FramesPerSecond, Seed));
				}
				const FString Where = FString::Printf(TEXT("%s %s at %.0f fps"), Creature.Name, Course.Name, FramesPerSecond);
				CheckTestWalk(*this, Where, Result, Rig);
				TestTrue(Where + TEXT(": about one look at the ground per step"),
					Result.NumQuestions < 2 * Result.NumSteps + 2 * NumSeeds * Rig.Legs.Num());
			}
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDLegsStepsTest, "RTS.PurpleDeath.Legs.StepsFollowSpeed",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPDLegsStepsTest::RunTest(const FString& Parameters)
{
	using namespace PDLegsTestPrivate;
	const FPDTestCreature Crawler = FPDTestCreature::MakeCrawler();
	const FPDLegRig Rig = MakeRig(*this, Crawler);
	FPDLegsRandom Random(1);
	FPDLegGait Gait;
	Gait.Init(Rig, Rig.Size, FPDLegsTuning(), Random);
	FPDGaitTiming Last = Gait.GetTiming(30.0);
	double LastSpeed = 30.0;
	for (const double Speed : {60.0, 120.0, 250.0, 500.0})
	{
		const FPDGaitTiming Timing = Gait.GetTiming(Speed);
		TestTrue(TEXT("quicker steps at a higher speed"), Timing.CycleSeconds < Last.CycleSeconds);
		TestTrue(TEXT("longer steps at a higher speed"),
			Timing.StanceSeconds * Speed > 0.99 * Last.StanceSeconds * LastSpeed);
		Last = Timing;
		LastSpeed = Speed;
	}

	// Two creatures of a pack do not step in time.
	const TArray<FPDTestCourse> Courses = FPDTestCourse::MakeAll(Crawler);
	TSet<int32> StepCounts;
	for (uint32 Seed = 1; Seed <= 6; ++Seed)
	{
		StepCounts.Add(WalkTestCourse(Rig, Courses[0], FrameSeconds, Seed).NumSteps);
	}
	TestTrue(TEXT("six Crawlers have cadences of their own"), StepCounts.Num() >= 3);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDLegsPlacingTest, "RTS.PurpleDeath.Legs.SpawnAndTeleport",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPDLegsPlacingTest::RunTest(const FString& Parameters)
{
	using namespace PDLegsTestPrivate;
	const FPDLegRig Rig = MakeRig(*this, FPDTestCreature::MakeCrawler());
	FPDLegsSolver Solver;
	Solver.Init(Rig, FPDLegsTuning(), 3);
	const auto CheckStands = [this, &Solver, &Rig](const FTransform& Place, const FString& When)
	{
		Solver.Restart(Place);
		Solver.Update(Place, 0.0);
		for (int32 Leg = 0; Leg < Rig.Legs.Num(); ++Leg)
		{
			const FVector Home = Place.TransformPosition(Rig.Legs[Leg].GetRestTip());
			const FVector Claw = Solver.GetDrawnJoint(Leg, Rig.Legs[Leg].NumParts);
			TestTrue(When + TEXT(": every claw stands in its place in the first frame"),
				FVector::Dist(Claw, Home) < 0.06 * Rig.Size && Solver.GetFeet()[Leg].State == EPDFootState::Planted);
		}
		TestTrue(When + TEXT(": the body stands at rest"), Solver.GetBodyPose().Offset.Size() < 0.05 * Rig.Size);
	};
	const FTransform Spawn(FQuat(FVector::UpVector, 1.0), FVector(500.0, -300.0, 40.0));
	TestTrue(TEXT("a new creature is set down"), Solver.GetHasToRestart(Spawn, FrameSeconds));
	CheckStands(Spawn, TEXT("spawn"));
	Stand(Solver, Spawn, 1.0);
	const FTransform Far(FQuat(FVector::UpVector, -2.0), FVector(4500.0, 2300.0, 90.0));
	TestTrue(TEXT("a jump sets it down anew"), Solver.GetHasToRestart(Far, FrameSeconds));
	CheckStands(Far, TEXT("teleport"));
	TestTrue(TEXT("a jump without a turn does so too"),
		Solver.GetHasToRestart(FTransform(Far.GetRotation(), Far.GetLocation() + FVector(0.0, 600.0, 0.0)), FrameSeconds));
	const FTransform Near(Far.GetRotation(), Far.GetLocation() + FVector(8.0, 0.0, 0.0));
	TestFalse(TEXT("walking is no jump"), Solver.GetHasToRestart(Near, FrameSeconds));
	TestTrue(TEXT("a long time without updates sets it down anew"), Solver.GetHasToRestart(Near, 2.0));
	Solver.SetIsFar(true);
	TestFalse(TEXT("going far away changes nothing"), Solver.GetHasToRestart(Near, FrameSeconds));
	Solver.SetIsFar(false);
	TestTrue(TEXT("coming back puts the claws on the real ground"), Solver.GetHasToRestart(Near, FrameSeconds));
	Solver.StartDeath(false);
	TestFalse(TEXT("a dead creature never gets up"), Solver.GetHasToRestart(Near, 2.0));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDLegsActionsTest, "RTS.PurpleDeath.Legs.Actions",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPDLegsActionsTest::RunTest(const FString& Parameters)
{
	using namespace PDLegsTestPrivate;
	const FTransform Place(FVector(100.0, 50.0, 0.0));
	const FPDLegRig Rig = MakeRig(*this, FPDTestCreature::MakeCrawler());

	// The lunge rears up first and then brings a claw to the target at the promised moment.
	FPDLegsSolver Solver;
	Solver.Init(Rig, FPDLegsTuning(), 2);
	Stand(Solver, Place, 1.0);
	const FVector Target = Place.GetLocation() + FVector(190.0, 20.0, 40.0);
	Solver.PlayLunge(Target, 1.0);
	double Highest = 0.0;
	double Time = 0.0;
	double NearestAtHit = MAX_dbl;
	Stand(Solver, Place, 1.0, [&]
	{
		Time += FrameSeconds;
		for (int32 Leg = 0; Leg < Rig.Legs.Num(); ++Leg)
		{
			const FVector Claw = Solver.GetDrawnJoint(Leg, Rig.Legs[Leg].NumParts);
			Highest = Time < FPDLegsSolver::LungeHitFraction ? FMath::Max(Highest, Claw.Z) : Highest;
			NearestAtHit = FMath::Abs(Time - FPDLegsSolver::LungeHitFraction) < 0.04
				? FMath::Min(NearestAtHit, FVector::Dist(Claw, Target)) : NearestAtHit;
		}
	});
	TestTrue(FString::Printf(TEXT("the front claws are raised before the stab (%.0f cm)"), Highest), Highest > 100.0);
	TestTrue(FString::Printf(TEXT("a claw hits the target in time (%.0f cm off)"), NearestAtHit), NearestAtHit < 40.0);
	Stand(Solver, Place, 1.5);
	TestFalse(TEXT("the lunge ends"), Solver.GetIsLunging());

	// Braced: wide and low, and a recoil that comes back.
	const double NormalRadius = GetMeanClawRadius(Solver);
	Solver.SetBraced(true);
	TestFalse(TEXT("bracing takes real steps"), Solver.GetIsBraceSettled());
	Stand(Solver, Place, 2.5);
	TestTrue(TEXT("the brace settles"), Solver.GetIsBraceSettled());
	TestTrue(TEXT("the claws stand wider"), GetMeanClawRadius(Solver) > NormalRadius + 0.1 * Rig.Size);
	const FVector Braced = Solver.GetBodyPose().Offset;
	TestTrue(TEXT("the body has sunk"), Braced.Z < -0.05 * Rig.Size);
	double FurthestBack = 0.0;
	double Slide = 0.0;
	const TArray<FPDFoot> FeetBefore = Solver.GetFeet();
	Solver.PlayRecoil(1.0, FVector::ZeroVector);
	Stand(Solver, Place, 0.5, [&]
	{
		FurthestBack = FMath::Min(FurthestBack, Solver.GetBodyPose().Offset.X - Braced.X);
		for (int32 Leg = 0; Leg < FeetBefore.Num(); ++Leg)
		{
			Slide = FMath::Max(Slide, FVector::Dist(FeetBefore[Leg].Position, Solver.GetDrawnJoint(Leg, Rig.Legs[Leg].NumParts)));
		}
	});
	TestTrue(FString::Printf(TEXT("the recoil pushes the body back (%.1f cm)"), FurthestBack), FurthestBack < -0.03 * Rig.Size);
	TestTrue(FString::Printf(TEXT("the claws hold on during the recoil (%.2f cm)"), Slide), Slide < LargestMiss);
	Stand(Solver, Place, 1.0);
	TestTrue(TEXT("the body comes back"), FMath::Abs(Solver.GetBodyPose().Offset.X - Braced.X) < 0.05 * Rig.Size);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDLegsBraceTest, "RTS.PurpleDeath.Legs.BraceInTime",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPDLegsBraceTest::RunTest(const FString& Parameters)
{
	using namespace PDLegsTestPrivate;
	// The Quill Walker fires this long after it has begun to brace.
	constexpr double SecondsToFirstShot = 1.5;
	const FPDLegRig Rig = MakeRig(*this, FPDTestCreature::MakeQuillWalker());
	for (uint32 Seed = 1; Seed <= 12; ++Seed)
	{
		FPDLegsSolver Solver;
		Solver.Init(Rig, FPDLegsTuning(), Seed);
		Stand(Solver, FTransform::Identity, 1.0);
		Solver.SetBraced(true);
		Stand(Solver, FTransform::Identity, SecondsToFirstShot);
		TestTrue(TEXT("the Quill Walker is braced before its first shot"), Solver.GetIsBraceSettled());
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDLegsRigTest, "RTS.PurpleDeath.Legs.Skeletons",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPDLegsRigTest::RunTest(const FString& Parameters)
{
	using namespace PDLegsTestPrivate;
	for (const FPDTestCreature& Creature : FPDTestCreature::MakeAll())
	{
		const FPDLegRig Rig = MakeRig(*this, Creature);
		for (const FPDLeg& Leg : Rig.Legs)
		{
			FPDLeg::FPose Pose;
			Leg.Solve(Leg.GetRestTip(), Pose);
			for (int32 Joint = 0; Joint <= Leg.NumParts; ++Joint)
			{
				TestTrue(TEXT("a claw at rest gives the rest pose"), FVector::Dist(Pose.Joints[Joint], Leg.RestJoints[Joint]) < 0.5 &&
					Pose.Rotations[Joint].AngularDistance(Leg.RestRotations[Joint]) < 0.02);
			}
		}
	}

	// A creature with a fringe and no legs, like the Ram, is moved without a crash.
	TArray<FPDRigBone> Bones = FPDTestCreature::MakeCrawler().MakeBones();
	Bones.SetNum(3);
	for (const TCHAR* const Name : {TEXT("cilia_l_01"), TEXT("cilia_l_02"), TEXT("cilia_r_01"), TEXT("cilia_r_02")})
	{
		FPDRigBone& Hair = Bones.AddDefaulted_GetRef();
		Hair.Name = Name;
		Hair.Parent = 1;
		Hair.RestPose = FTransform(FVector(0.0, Bones.Num() < 6 ? -40.0 : 40.0, 40.0));
	}
	FPDLegRig Rig;
	FString Problem;
	TestTrue(TEXT("a skeleton without legs is fine"), Rig.Read(MoveTemp(Bones), Problem) && Problem.IsEmpty());
	TestEqual(TEXT("its hairs are found"), Rig.Fringe.Num(), 4);
	const FPDTestCourse Walk = FPDTestCourse::MakeAll(FPDTestCreature::MakeCrawler())[1];
	const FPDTestResult Result = WalkTestCourse(Rig, Walk, FrameSeconds, 1);
	TestEqual(TEXT("it asks for no ground"), Result.NumQuestions, 0);

	// The teeth of the Ram stand in a ring and point forward; each has to open away from its middle.
	TArray<FPDRigBone> Mouth = FPDTestCreature::MakeCrawler().MakeBones();
	Mouth.SetNum(2);
	for (const FVector& Tooth : {FVector(122.0, -63.0, 91.0), FVector(122.0, 19.0, 135.0),
		FVector(122.0, 63.0, 53.0), FVector(122.0, -19.0, 9.0)})
	{
		FPDRigBone& Jaw = Mouth.AddDefaulted_GetRef();
		Jaw.Name = FString::Printf(TEXT("jaw_%02d"), Mouth.Num() - 2);
		Jaw.Parent = 1;
		Jaw.RestPose = FTransform(Tooth);
	}
	Rig.Read(MoveTemp(Mouth), Problem);
	TestEqual(TEXT("the teeth are found"), Rig.Jaws.Num(), 4);
	for (const FPDJaw& Jaw : Rig.Jaws)
	{
		const FVector Outward = (Rig.Bones[Jaw.Bone].RestPose.GetLocation() - FVector(122.0, 0.0, 72.0)).GetSafeNormal();
		const FVector Point = FQuat(Jaw.Hinge, 0.4).RotateVector(FVector::ForwardVector);
		TestTrue(TEXT("a tooth opens straight outward"),
			FVector::Dist(Point, FVector::ForwardVector * FMath::Cos(0.4) + Outward * FMath::Sin(0.4)) < 0.02);
	}

	FString MissingBody;
	TestFalse(TEXT("a skeleton without a body is refused"), Rig.Read(TArray<FPDRigBone>(), MissingBody));
	TestFalse(TEXT("and the reason is told"), MissingBody.IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDLegsCostTest, "RTS.PurpleDeath.Legs.Cost",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPDLegsCostTest::RunTest(const FString& Parameters)
{
	using namespace PDLegsTestPrivate;
	constexpr int32 NumCrawlers = 60;
	constexpr double MostMilliseconds = 1.0;
	const FPDTestCreature Crawler = FPDTestCreature::MakeCrawler();
	const FPDLegRig Rig = MakeRig(*this, Crawler);
	double Fastest = MAX_dbl;
	for (uint32 Seed = 1; Seed <= 5; ++Seed)
	{
		// The quietest of a few runs: other programs only ever make it slower.
		Fastest = FMath::Min(Fastest,
			WalkTestCourse(Rig, FPDTestCourse::MakeAll(Crawler)[0], FrameSeconds, Seed).MicrosecondsPerUpdate);
	}
	const double Milliseconds = Fastest * NumCrawlers / 1000.0;
	AddInfo(FString::Printf(TEXT("%.2f us per Crawler, %.3f ms for %d on the workers"), Fastest, Milliseconds, NumCrawlers));
	TestTrue(FString::Printf(TEXT("%d running Crawlers cost %.3f ms"), NumCrawlers, Milliseconds), Milliseconds < MostMilliseconds);
	return true;
}

#endif
