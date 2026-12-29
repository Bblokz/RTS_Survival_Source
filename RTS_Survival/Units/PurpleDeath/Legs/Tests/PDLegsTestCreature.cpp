// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDLegsTestCreature.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "HAL/PlatformTime.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"

namespace PDLegsTestPrivate
{
	double GetRamp(const double Seconds, const double Start, const double End)
	{
		return FMath::Clamp((Seconds - Start) / (End - Start), 0.0, 1.0);
	}

	double GetKerbs(const double X, const double Y)
	{
		constexpr double KerbHeight = 18.0;
		const double Kerb = FMath::Fmod(FMath::Abs(X + 1000.0), 260.0) < 120.0 ? KerbHeight : 0.0;
		return Kerb + 9.0 * FMath::Sin(X * 0.031 + Y * 0.02) + 5.0 * FMath::Sin(Y * 0.09);
	}

	double GetHill(const double X, const double Y)
	{
		return 0.45 * FMath::Clamp(X - 150.0, 0.0, 500.0) + 0.1 * Y;
	}

	void AddBone(TArray<FPDRigBone>& Bones, const FString& Name, const int32 Parent, const FVector& Location)
	{
		FPDRigBone& Bone = Bones.AddDefaulted_GetRef();
		Bone.Name = Name;
		Bone.Parent = Parent;
		Bone.RestPose = FTransform(Location);
	}

	/** One frame of what is drawn. */
	struct FDrawn
	{
		TArray<FPDFoot> Feet;
		TArray<FVector> Claws;
		// Where each planted claw came down.
		TArray<FVector> Landed;
		// Seen from the creature, but its height in the world: a kerb lifts the creature, not at once the body.
		FVector BodyPlace;
		FQuat BodyTurn;
	};

	bool GetIsActing(const FPDLegsSolver& Solver)
	{
		return Solver.GetIsDead() || Solver.GetIsLunging();
	}

	void MeasureLegs(const FPDLegsSolver& Solver, FDrawn& OutDrawn, FPDTestResult& Result)
	{
		const FPDLegRig& Rig = Solver.GetRig();
		int32 NumInAir = 0;
		OutDrawn.Feet = Solver.GetFeet();
		for (int32 Leg = 0; Leg < Rig.Legs.Num(); ++Leg)
		{
			const FPDLeg& RigLeg = Rig.Legs[Leg];
			const FPDLeg::FPose& Pose = Solver.GetLegPoses()[Leg];
			const FVector Claw = Solver.GetDrawnJoint(Leg, RigLeg.NumParts);
			OutDrawn.Claws.Add(Claw);
			for (int32 Part = 0; Part < RigLeg.NumParts; ++Part)
			{
				const double Length = FVector::Dist(Pose.Joints[Part], Pose.Joints[Part + 1]);
				Result.LargestStretch = FMath::Max(Result.LargestStretch, FMath::Abs(Length - RigLeg.PartLengths[Part]));
			}
			if (GetIsActing(Solver))
			{
				continue;
			}
			const FPDFoot& Foot = OutDrawn.Feet[Leg];
			const FPDFoot& Next = OutDrawn.Feet[(Leg + 1) % Rig.Legs.Num()];
			const bool bIsPlanted = Foot.State == EPDFootState::Planted;
			NumInAir += bIsPlanted ? 0 : 1;
			Result.NumNeighboursInAir += not bIsPlanted && Next.State != EPDFootState::Planted ? 1 : 0;
			Result.LargestMiss = bIsPlanted ? FMath::Max(Result.LargestMiss, FVector::Dist(Claw, Foot.Position)) : Result.LargestMiss;
			// A leg that is almost straight has to tilt its foot to reach.
			const bool bIsStraight = FVector::Dist(Pose.Joints[0], Pose.Joints[RigLeg.NumParts]) > 0.9 * RigLeg.Length;
			if (RigLeg.bHasFoot && bIsPlanted && not bIsStraight)
			{
				const FVector FootDirection = (Pose.Joints[3] - Pose.Joints[2]).GetSafeNormal();
				const FVector RestFoot = (RigLeg.RestJoints[3] - RigLeg.RestJoints[2]).GetSafeNormal();
				Result.LargestFootLean = FMath::Max(Result.LargestFootLean, FMath::Abs(
					FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(-FootDirection.Z, -1.0, 1.0)) - FMath::Acos(-RestFoot.Z))));
			}
			// The knee stays above or outside of the line from the hip to the claw.
			const FVector Line = (Pose.Joints[RigLeg.NumParts] - Pose.Joints[0]).GetSafeNormal();
			const FVector Knee = Pose.Joints[1] - Pose.Joints[0];
			const FVector Rest = RigLeg.GetRestTip() - RigLeg.GetHip();
			const FVector OutAndUp = FVector(Rest.X, Rest.Y, 0.0).GetSafeNormal() + FVector::UpVector;
			const FVector KneeSide = Knee - Line * FVector::DotProduct(Knee, Line);
			Result.NumKneesDown += FVector::DotProduct(KneeSide, OutAndUp) < -1.0 ? 1 : 0;
		}
		Result.MostInAir = FMath::Max(Result.MostInAir, NumInAir);
		OutDrawn.Landed = OutDrawn.Claws;
		const FPDBodyPose& Body = Solver.GetBodyPose();
		OutDrawn.BodyPlace = Body.Offset;
		OutDrawn.BodyPlace.Z = Solver.GetMotion().ToWorld(Body.ToComponent(Rig.HipCentre)).Z;
		OutDrawn.BodyTurn = Body.Rotation;
	}

	void MeasureMovement(const FDrawn& Last, FDrawn& Now, const double Seconds, FPDTestResult& Result)
	{
		for (int32 Leg = 0; Leg < Now.Claws.Num(); ++Leg)
		{
			const double Travel = FVector::Dist(Last.Claws[Leg], Now.Claws[Leg]);
			const bool bWasPlanted = Last.Feet[Leg].State == EPDFootState::Planted;
			const bool bIsPlanted = Now.Feet[Leg].State == EPDFootState::Planted;
			if (bWasPlanted && bIsPlanted)
			{
				// From where it came down, so that creeping counts as well as slipping.
				Now.Landed[Leg] = Last.Landed[Leg];
				Result.LargestSlide = FMath::Max(Result.LargestSlide, FVector::Dist(Now.Landed[Leg], Now.Claws[Leg]));
			}
			Result.NumSteps += bWasPlanted && not bIsPlanted ? 1 : 0;
			Result.FastestClaw = FMath::Max(Result.FastestClaw, Travel / Seconds);
		}
		Result.FastestBody = FMath::Max(Result.FastestBody, FVector::Dist(Last.BodyPlace, Now.BodyPlace) / Seconds);
		Result.FastestTurn = FMath::Max(Result.FastestTurn, Last.BodyTurn.AngularDistance(Now.BodyTurn) / Seconds);
	}

	/** A line for the plot script: time, creature, body, then the joints of every leg. */
	FString GetRecord(const FPDLegsSolver& Solver, const double Seconds, const FTransform& Place)
	{
		const FPDLegRig& Rig = Solver.GetRig();
		const FPDCreatureMotion& Motion = Solver.GetMotion();
		const FPDBodyPose& Pose = Solver.GetBodyPose();
		const FQuat BodyTurn = Motion.Rotation * Pose.Rotation;
		const FVector Body = Motion.ToWorld(Pose.ToComponent(Rig.HipCentre));
		const FVector Up = BodyTurn.GetUpVector();
		const FVector Forward = BodyTurn.GetForwardVector();
		const FVector At = Place.GetLocation();
		FString Line = FString::Printf(TEXT("%.4f,%.2f,%.2f,%.2f,%.4f"), Seconds, At.X, At.Y, At.Z,
			FMath::DegreesToRadians(Place.Rotator().Yaw));
		for (const FVector& Vector : {Body, Up, Forward})
		{
			Line += FString::Printf(TEXT(",%.4f,%.4f,%.4f"), Vector.X, Vector.Y, Vector.Z);
		}
		Line += FString::Printf(TEXT(",%d"), Rig.Legs.Num());
		for (int32 Leg = 0; Leg < Rig.Legs.Num(); ++Leg)
		{
			Line += FString::Printf(TEXT(",%d,%d"), static_cast<int32>(Solver.GetFeet()[Leg].State), Rig.Legs[Leg].NumParts);
			for (int32 Joint = 0; Joint <= Rig.Legs[Leg].NumParts; ++Joint)
			{
				const FVector Point = Solver.GetDrawnJoint(Leg, Joint);
				Line += FString::Printf(TEXT(",%.2f,%.2f,%.2f"), Point.X, Point.Y, Point.Z);
			}
		}
		return Line;
	}

	void AnswerQuestions(const FPDTestCourse& Course, FPDLegsSolver& Solver, FPDTestResult& Result)
	{
		TArray<FPDGroundQuestion> Questions;
		Solver.GetGroundQuestions(Questions);
		for (const FPDGroundQuestion& Question : Questions)
		{
			++Result.NumQuestions;
			const FVector& From = Question.From;
			Solver.AnswerGround(Question.Leg, true, FVector(From.X, From.Y, Course.GetGround(From.X, From.Y)));
		}
	}
}

TArray<FPDRigBone> FPDTestCreature::MakeBones() const
{
	using namespace PDLegsTestPrivate;
	TArray<FPDRigBone> Bones;
	AddBone(Bones, TEXT("root"), INDEX_NONE, FVector::ZeroVector);
	AddBone(Bones, TEXT("body"), 0, FVector(0.0, 0.0, HipHeight));
	AddBone(Bones, TEXT("head"), 1, FVector(HipRadius, 0.0, 2.5 * HipHeight));
	for (int32 Leg = 0; Leg < LegAzimuths.Num(); ++Leg)
	{
		const FVector Outward = FRotator(0.0, LegAzimuths[Leg], 0.0).Vector();
		const FString Prefix = FString::Printf(TEXT("leg_%02d_"), Leg + 1);
		AddBone(Bones, Prefix + TEXT("a"), 1, Outward * HipRadius + FVector(0.0, 0.0, HipHeight));
		AddBone(Bones, Prefix + TEXT("b"), Bones.Num() - 1, Outward * KneeRadius + FVector(0.0, 0.0, KneeHeight));
		if (bHasThreeParts)
		{
			AddBone(Bones, Prefix + TEXT("c"), Bones.Num() - 1,
				Outward * (0.5 * KneeRadius + 0.62 * ClawRadius) + FVector(0.0, 0.0, 0.55 * KneeHeight));
		}
		if (FootLength > 0.0)
		{
			AddBone(Bones, Prefix + TEXT("c"), Bones.Num() - 1,
				Outward * (ClawRadius - 0.25 * FootLength) + FVector(0.0, 0.0, 0.97 * FootLength));
		}
		AddBone(Bones, Prefix + TEXT("tip"), Bones.Num() - 1, Outward * ClawRadius);
	}
	return Bones;
}

FPDTestCreature FPDTestCreature::MakeCrawler()
{
	FPDTestCreature Creature;
	Creature.Name = TEXT("crawler");
	Creature.LegAzimuths = {-30.0, 30.0, -90.0, 90.0, -150.0, 150.0};
	return Creature;
}

FPDTestCreature FPDTestCreature::MakeQuillWalker()
{
	FPDTestCreature Creature = MakeCrawler();
	Creature.Name = TEXT("quill");
	Creature.HipRadius = 70.0;
	Creature.HipHeight = 130.0;
	Creature.KneeRadius = 205.0;
	Creature.KneeHeight = 260.0;
	Creature.ClawRadius = 305.0;
	Creature.Speed = 350.0;
	Creature.Nimble = 0.5;
	return Creature;
}

FPDTestCreature FPDTestCreature::MakeFootedWalker()
{
	FPDTestCreature Creature = MakeQuillWalker();
	Creature.Name = TEXT("footed");
	Creature.FootLength = 35.0;
	return Creature;
}

FPDTestCreature FPDTestCreature::MakeMortarBloom()
{
	FPDTestCreature Creature;
	Creature.Name = TEXT("bloom");
	Creature.LegAzimuths = {-36.0, 36.0, -108.0, 108.0, 180.0};
	Creature.HipRadius = 60.0;
	Creature.HipHeight = 110.0;
	Creature.KneeRadius = 170.0;
	Creature.KneeHeight = 200.0;
	Creature.ClawRadius = 240.0;
	Creature.bHasThreeParts = true;
	Creature.Speed = 250.0;
	Creature.Nimble = 0.5;
	return Creature;
}

FPDTestCreature FPDTestCreature::MakeFourLegged()
{
	FPDTestCreature Creature;
	Creature.Name = TEXT("four");
	Creature.LegAzimuths = {-45.0, 45.0, -135.0, 135.0};
	Creature.HipRadius = 40.0;
	Creature.HipHeight = 80.0;
	Creature.KneeRadius = 110.0;
	Creature.KneeHeight = 140.0;
	Creature.ClawRadius = 160.0;
	Creature.Speed = 400.0;
	Creature.Nimble = 0.8;
	return Creature;
}

TArray<FPDTestCreature> FPDTestCreature::MakeAll()
{
	return {MakeCrawler(), MakeQuillWalker(), MakeFootedWalker(), MakeMortarBloom(), MakeFourLegged()};
}

TArray<FPDRigBone> FPDTestCreature::MakeRamBones()
{
	using namespace PDLegsTestPrivate;
	TArray<FPDRigBone> Bones;
	AddBone(Bones, TEXT("root"), INDEX_NONE, FVector::ZeroVector);
	AddBone(Bones, TEXT("body"), 0, FVector(0.0, 0.0, 72.0));
	const FVector Teeth[] = {FVector(122.0, -63.0, 91.0), FVector(122.0, 19.0, 135.0), FVector(122.0, 63.0, 53.0), FVector(122.0, -19.0, 9.0)};
	for (int32 Tooth = 0; Tooth < 4; ++Tooth)
	{
		AddBone(Bones, FString::Printf(TEXT("jaw_%02d"), Tooth + 1), 1, Teeth[Tooth]);
	}
	for (int32 Hair = 1; Hair <= 14; ++Hair)
	{
		const double X = 120.0 - 18.0 * Hair;
		AddBone(Bones, FString::Printf(TEXT("cilia_l_%02d"), Hair), 1, FVector(X, -65.0, 52.0));
		AddBone(Bones, FString::Printf(TEXT("cilia_r_%02d"), Hair), 1, FVector(X, 65.0, 52.0));
	}
	return Bones;
}

TArray<FPDTestCourse> FPDTestCourse::MakeAll(const FPDTestCreature& Creature)
{
	using namespace PDLegsTestPrivate;
	const double Speed = Creature.Speed;
	const double Nimble = Creature.Nimble;
	TArray<FPDTestCourse> Courses;
	const auto Add = [&Courses](const TCHAR* Name, const double Seconds, TFunction<double(double)> GetSpeed) -> FPDTestCourse&
	{
		FPDTestCourse& Course = Courses.AddDefaulted_GetRef();
		Course.Name = Name;
		Course.Seconds = Seconds;
		Course.GetSpeed = MoveTemp(GetSpeed);
		return Course;
	};
	Add(TEXT("full"), 5.0, [=](const double Time) { return Speed * GetRamp(Time, 0.5, 0.5 + 0.3 / Nimble); });
	Add(TEXT("walk"), 6.0, [=](const double Time) { return 0.35 * Speed * GetRamp(Time, 0.5, 0.9); });
	Add(TEXT("slow"), 8.0, [=](const double Time) { return 0.12 * Speed * GetRamp(Time, 0.5, 0.9); });
	Add(TEXT("startstop"), 9.0, [=](const double Time)
	{
		const double Part = FMath::Fmod(Time, 3.0);
		return Speed * (GetRamp(Part, 0.4, 0.4 + 0.25 / Nimble) - GetRamp(Part, 1.7, 1.7 + 0.2 / Nimble));
	});
	Add(TEXT("curve"), 8.0, [=](const double Time) { return 0.7 * Speed * GetRamp(Time, 0.4, 0.8); })
		.GetYawRate = [=](const double Time) { return 1.2 * Nimble * FMath::Sin(Time * 1.1); };
	Add(TEXT("spot"), 8.0, [](double) { return 0.0; }).GetYawRate = [=](const double Time)
	{
		return Nimble * (1.6 * (GetRamp(Time, 0.5, 0.8) - GetRamp(Time, 3.0, 3.2)) -
			2.6 * (GetRamp(Time, 4.0, 4.2) - GetRamp(Time, 6.0, 6.2)));
	};
	Add(TEXT("stand"), 25.0, [](double) { return 0.0; });
	// Strides that somebody has tuned too long for the legs: they have to step before their turn.
	FPDLegsTuning& LongStrides = Add(TEXT("overlong"), 5.0, [=](const double Time)
	{
		return 0.8 * Speed * GetRamp(Time, 0.5, 0.5 + 0.3 / Nimble);
	}).Tuning;
	LongStrides.StrideScale = 2.f;
	LongStrides.MaxHalfStride = 0.5f;
	Add(TEXT("shoved"), 6.0, [](double) { return 0.0; }).OnFrame = [=](
		const double Time, const double FrameSeconds, FPDLegsSolver&, FTransform& Place)
	{
		// Pushed aside twice, faster than it would walk from standing.
		const double Push = GetRamp(Time, 1.0, 1.2) - GetRamp(Time, 1.6, 1.8) - GetRamp(Time, 3.0, 3.2) + GetRamp(Time, 3.8, 4.0);
		Place.AddToTranslation(FVector(0.0, 0.6 * Speed * Push * FrameSeconds, 0.0));
	};
	Add(TEXT("rough"), 8.0, [=](const double Time) { return 0.6 * Speed * GetRamp(Time, 0.4, 0.8); }).GetGround = &GetKerbs;
	Add(TEXT("slope"), 8.0, [=](const double Time) { return 0.5 * Speed * GetRamp(Time, 0.4, 0.8); }).GetGround = &GetHill;
	return Courses;
}

void FPDTestResult::Merge(const FPDTestResult& Other)
{
	LargestSlide = FMath::Max(LargestSlide, Other.LargestSlide);
	LargestStretch = FMath::Max(LargestStretch, Other.LargestStretch);
	LargestMiss = FMath::Max(LargestMiss, Other.LargestMiss);
	LargestFootLean = FMath::Max(LargestFootLean, Other.LargestFootLean);
	MostInAir = FMath::Max(MostInAir, Other.MostInAir);
	NumNeighboursInAir += Other.NumNeighboursInAir;
	NumKneesDown += Other.NumKneesDown;
	NumSteps += Other.NumSteps;
	NumQuestions += Other.NumQuestions;
	FastestClaw = FMath::Max(FastestClaw, Other.FastestClaw);
	FastestBody = FMath::Max(FastestBody, Other.FastestBody);
	FastestTurn = FMath::Max(FastestTurn, Other.FastestTurn);
	MicrosecondsPerUpdate = FMath::Max(MicrosecondsPerUpdate, Other.MicrosecondsPerUpdate);
}

FPDTestResult WalkTestCourse(
	FPDLegRig Rig, const FPDTestCourse& Course, const double FrameSeconds, const uint32 Seed, const FString& RecordTo)
{
	using namespace PDLegsTestPrivate;
	FPDTestResult Result;
	FPDLegsSolver Solver;
	Solver.Init(MoveTemp(Rig), Course.Tuning, Seed);
	FTransform Place(FVector(0.0, 0.0, Course.GetGround(0.0, 0.0)));
	double Yaw = 0.0;
	FDrawn Last;
	TArray<FString> Lines;
	uint64 Cycles = 0;
	int32 NumFrames = 0;
	for (double Time = 0.0; Time < Course.Seconds; Time += FrameSeconds, ++NumFrames)
	{
		Yaw += Course.GetYawRate(Time) * FrameSeconds;
		const FQuat Heading(FVector::UpVector, Yaw);
		FVector Location = Place.GetLocation() + Heading.GetForwardVector() * (Course.GetSpeed(Time) * FrameSeconds);
		Location.Z = Course.GetGround(Location.X, Location.Y);
		Place = FTransform(Heading, Location);
		if (Course.OnFrame)
		{
			Course.OnFrame(Time, FrameSeconds, Solver, Place);
		}
		const bool bRestarts = Solver.GetHasToRestart(Place, FrameSeconds);
		if (bRestarts)
		{
			Solver.Restart(Place);
		}
		AnswerQuestions(Course, Solver, Result);
		const uint64 Start = FPlatformTime::Cycles64();
		Solver.Update(Place, bRestarts ? 0.0 : FrameSeconds);
		Cycles += FPlatformTime::Cycles64() - Start;
		FDrawn Now;
		MeasureLegs(Solver, Now, Result);
		if (not bRestarts && Last.Claws.Num() > 0)
		{
			MeasureMovement(Last, Now, FrameSeconds, Result);
		}
		Last = MoveTemp(Now);
		if (not RecordTo.IsEmpty())
		{
			Lines.Add(GetRecord(Solver, Time, Place));
		}
	}
	Result.MicrosecondsPerUpdate = FPlatformTime::ToMilliseconds64(Cycles) * 1000.0 / FMath::Max(NumFrames, 1);
	if (not RecordTo.IsEmpty())
	{
		FFileHelper::SaveStringArrayToFile(Lines, *RecordTo);
	}
	return Result;
}

void CheckTestWalk(FAutomationTestBase& Test, const FString& Where, const FPDTestResult& Result, const FPDLegRig& Rig)
{
	constexpr double LargestSlide = 1.0;
	constexpr double LargestStretch = 0.1;
	constexpr double LargestMiss = 1.0;
	constexpr double LargestFootLean = 12.0;
	constexpr double Gravity = 980.0;
	// Speeds compared to the creature's own measure of speed, sqrt(gravity * leg length).
	constexpr double FastestClawFactor = 13.0;
	constexpr double FastestBodyFactor = 1.6;
	constexpr double FastestTurn = 4.0;
	const double SpeedMeasure = FMath::Sqrt(Gravity * Rig.Size);
	Test.TestTrue(FString::Printf(TEXT("%s: planted claws do not slide (%.3f cm)"), *Where, Result.LargestSlide),
		Result.LargestSlide < LargestSlide);
	Test.TestTrue(FString::Printf(TEXT("%s: no bone stretches (%.3f cm)"), *Where, Result.LargestStretch),
		Result.LargestStretch < LargestStretch);
	Test.TestTrue(FString::Printf(TEXT("%s: planted claws stay in reach (%.3f cm)"), *Where, Result.LargestMiss),
		Result.LargestMiss < LargestMiss);
	Test.TestTrue(FString::Printf(TEXT("%s: feet stand upright (%.1f degrees off)"), *Where, Result.LargestFootLean),
		Result.LargestFootLean < LargestFootLean);
	Test.TestTrue(FString::Printf(TEXT("%s: half of the legs stand (%d in the air)"), *Where, Result.MostInAir),
		Result.MostInAir <= Rig.Legs.Num() / 2);
	Test.TestEqual(Where + TEXT(": neighbours in the air together"), Result.NumNeighboursInAir, 0);
	Test.TestEqual(Where + TEXT(": knees turned over"), Result.NumKneesDown, 0);
	Test.TestTrue(FString::Printf(TEXT("%s: no claw jumps (%.0f cm/s)"), *Where, Result.FastestClaw),
		Result.FastestClaw < FastestClawFactor * SpeedMeasure);
	Test.TestTrue(FString::Printf(TEXT("%s: the body does not jump (%.0f cm/s)"), *Where, Result.FastestBody),
		Result.FastestBody < FastestBodyFactor * SpeedMeasure);
	Test.TestTrue(FString::Printf(TEXT("%s: the body does not twitch (%.1f rad/s)"), *Where, Result.FastestTurn),
		Result.FastestTurn < FastestTurn);
}

#endif
