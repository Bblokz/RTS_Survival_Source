// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDLegsTestDeath.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"

namespace PDLegsTestDeathPrivate
{
	constexpr double Gravity = 980.0;
	constexpr double SecondsAlive = 1.5;
	constexpr double LongestDeath = 14.0;
	constexpr double LyingDegrees = 65.0;

	/** Every joint and claw as it is drawn, in the world. */
	TArray<FVector> GetJoints(const FPDLegsSolver& Solver)
	{
		TArray<FVector> Joints;
		for (int32 Leg = 0; Leg < Solver.GetRig().Legs.Num(); ++Leg)
		{
			for (int32 Joint = 1; Joint <= Solver.GetRig().Legs[Leg].NumParts; ++Joint)
			{
				Joints.Add(Solver.GetDrawnJoint(Leg, Joint));
			}
		}
		return Joints;
	}

	double GetGap(const FPDLegsSolver& Solver, const FPDHullBall& Ball)
	{
		return Solver.GetMotion().ToWorld(Solver.GetBodyPose().ToComponent(Ball.Centre)).Z - Ball.Radius;
	}

	const FPDHullBall& GetHeadBall(const FPDLegRig& Rig)
	{
		int32 Highest = 0;
		for (int32 Ball = 0; Ball < Rig.Hull.Num(); ++Ball)
		{
			Highest = Rig.Hull[Ball].Centre.Z > Rig.Hull[Highest].Centre.Z ? Ball : Highest;
		}
		return Rig.Hull[Highest];
	}

	double GetLowestGap(const FPDLegsSolver& Solver)
	{
		double Lowest = MAX_dbl;
		for (const FPDHullBall& Ball : Solver.GetRig().Hull)
		{
			Lowest = FMath::Min(Lowest, GetGap(Solver, Ball));
		}
		return Lowest;
	}

	double GetTop(const FPDLegsSolver& Solver)
	{
		double Top = -MAX_dbl;
		for (const FVector& Joint : GetJoints(Solver))
		{
			Top = FMath::Max(Top, Joint.Z);
		}
		for (const FPDHullBall& Ball : Solver.GetRig().Hull)
		{
			Top = FMath::Max(Top, GetGap(Solver, Ball) + 2.0 * Ball.Radius);
		}
		return Top;
	}

	double GetStretch(const FPDLegsSolver& Solver)
	{
		double Largest = 0.0;
		for (int32 Leg = 0; Leg < Solver.GetRig().Legs.Num(); ++Leg)
		{
			const FPDLeg& RigLeg = Solver.GetRig().Legs[Leg];
			for (int32 Part = 0; Part < RigLeg.NumParts; ++Part)
			{
				const double Length = FVector::Dist(Solver.GetDrawnJoint(Leg, Part), Solver.GetDrawnJoint(Leg, Part + 1));
				Largest = FMath::Max(Largest, FMath::Abs(Length - RigLeg.PartLengths[Part]));
			}
		}
		return Largest;
	}

	double GetFurthest(const TArray<FVector>& From, const TArray<FVector>& To)
	{
		double Furthest = 0.0;
		for (int32 Joint = 0; Joint < From.Num(); ++Joint)
		{
			Furthest = FMath::Max(Furthest, FVector::Dist(From[Joint], To[Joint]));
		}
		return Furthest;
	}

	double GetClawRadius(const FPDLegsSolver& Solver)
	{
		const FVector Middle = Solver.GetMotion().ToWorld(Solver.GetBodyPose().ToComponent(Solver.GetRig().HipCentre));
		double Sum = 0.0;
		for (int32 Leg = 0; Leg < Solver.GetRig().Legs.Num(); ++Leg)
		{
			Sum += FVector::Dist(Middle, Solver.GetDrawnJoint(Leg, Solver.GetRig().Legs[Leg].NumParts));
		}
		return Sum / Solver.GetRig().Legs.Num();
	}

	FTransform Walk(FPDLegsSolver& Solver, const FPDTestDeath& Death)
	{
		FTransform Place;
		for (double Time = 0.0; Time < SecondsAlive; Time += Death.FrameSeconds)
		{
			Place.AddToTranslation(FVector(Death.Speed * Death.FrameSeconds, 0.0, 0.0));
			const bool bRestarts = Solver.GetHasToRestart(Place, Death.FrameSeconds);
			if (bRestarts)
			{
				Solver.Restart(Place);
			}
			Solver.Update(Place, bRestarts ? 0.0 : Death.FrameSeconds);
		}
		return Place;
	}

	void LookWhileItFalls(const FPDLegsSolver& Solver, const TArray<FVector>& Last, const TArray<FVector>& Now,
		const double Seconds, FPDTestDeathResult& Result)
	{
		const double Size = Solver.GetRig().Size;
		Result.LargestStretch = FMath::Max(Result.LargestStretch, GetStretch(Solver));
		Result.FastestJoint = FMath::Max(Result.FastestJoint, GetFurthest(Last, Now) / Seconds / FMath::Sqrt(Gravity * Size));
		Result.DeepestBody = FMath::Min(Result.DeepestBody, GetLowestGap(Solver) / Size);
		for (const FVector& Joint : Now)
		{
			Result.DeepestJoint = FMath::Min(Result.DeepestJoint, Joint.Z / Size);
		}
	}
}

FPDTestDeathResult WatchTestDeath(const FPDLegRig& Rig, const FPDTestDeath& Death)
{
	using namespace PDLegsTestDeathPrivate;
	FPDTestDeathResult Result;
	FPDLegsSolver Solver;
	const FPDLegsTuning Tuning;
	Solver.Init(Rig, Tuning, Death.Seed);
	FTransform Place = Walk(Solver, Death);
	const double RadiusAlive = GetClawRadius(Solver);
	TArray<FPDHullBall> Load;
	for (const FPDHullBall& Ball : Death.Load)
	{
		Load.Add({Solver.GetMotion().ToWorld(Solver.GetBodyPose().ToComponent(Ball.Centre)), Ball.Radius});
	}
	Solver.StartDeath(Death.bIsSquad, Death.Push, Load);

	TArray<FVector> Last = GetJoints(Solver);
	TArray<FVector> Lying;
	FVector LastBody = Solver.GetBodyPose().Offset;
	const double Lasts = Death.bIsSquad ? 0.95 * Tuning.DeathSeconds : LongestDeath;
	const double LooksUntil = Death.bIsSquad ? 0.6 * Tuning.DeathSeconds : LongestDeath;
	for (double Time = Death.FrameSeconds; Time < Lasts && (Death.bIsSquad || not Solver.GetDeath().GetIsStill()); Time += Death.FrameSeconds)
	{
		Solver.Update(Place, Death.FrameSeconds);
		const TArray<FVector> Now = GetJoints(Solver);
		if (Time < LooksUntil)
		{
			LookWhileItFalls(Solver, Last, Now, Death.FrameSeconds, Result);
			Result.HeadGap = GetGap(Solver, GetHeadBall(Rig)) / Rig.Size;
			Result.BodyGap = GetLowestGap(Solver) / Rig.Size;
			Result.Curled = GetClawRadius(Solver) / RadiusAlive;
			const double Speed = FVector::Dist(LastBody, Solver.GetBodyPose().Offset) / Death.FrameSeconds / Rig.Size;
			Result.LastSpeed = Speed > UE_DOUBLE_SMALL_NUMBER ? Speed : Result.LastSpeed;
			LastBody = Solver.GetBodyPose().Offset;
		}
		const double Roll = FMath::RadiansToDegrees(Solver.GetDeath().GetRoll());
		Result.SecondsToLie = Result.SecondsToLie == 0.0 && Roll > LyingDegrees ? Time : Result.SecondsToLie;
		if (Lying.IsEmpty() && Result.SecondsToLie > 0.0 && Time > 2.0 * Result.SecondsToLie + 1.0)
		{
			Lying = Now;
		}
		if (not Lying.IsEmpty() && Time < LooksUntil)
		{
			Result.LateTwitch = FMath::Max(Result.LateTwitch, GetFurthest(Last, Now) / Death.FrameSeconds / Rig.Size);
		}
		Last = Now;
	}
	Result.RollDegrees = FMath::RadiansToDegrees(Solver.GetDeath().GetRoll());
	Result.FallsTo = Solver.GetBodyPose().Rotation.RotateVector(FVector::UpVector);
	Result.FallsTo = FVector(Result.FallsTo.X, Result.FallsTo.Y, 0.0).GetSafeNormal();
	Result.TopWhenRemoved = GetTop(Solver) / Rig.Size;

	// A dead vehicle is moved into the ground by its actor.
	const FVector Down(0.0, 0.0, -100.0);
	Place.AddToTranslation(Down);
	Solver.Update(Place, Death.FrameSeconds);
	const TArray<FVector> Sunk = GetJoints(Solver);
	for (int32 Joint = 0; Joint < Last.Num() && not Death.bIsSquad; ++Joint)
	{
		Result.LeftBehind = FMath::Max(Result.LeftBehind, FVector::Dist(Last[Joint] + Down, Sunk[Joint]));
	}
	return Result;
}

void CheckTestDeath(
	FAutomationTestBase& Test, const FString& Where, const FPDTestDeath& Death, const FPDTestDeathResult& Result)
{
	constexpr double LeastRoll = 70.0;
	constexpr double MostRoll = 140.0;
	constexpr double LargestGap = 0.05;
	constexpr double DeepestBody = 0.05;
	constexpr double DeepestJoint = 0.12;
	constexpr double FastestJoint = 6.0;
	Test.TestTrue(FString::Printf(TEXT("%s: it topples (%.0f degrees)"), *Where, Result.RollDegrees),
		Result.RollDegrees > LeastRoll && Result.RollDegrees < MostRoll);
	Test.TestTrue(FString::Printf(TEXT("%s: its head lies on the ground (%.3f)"), *Where, Result.HeadGap),
		FMath::Abs(Result.HeadGap) < LargestGap);
	Test.TestTrue(FString::Printf(TEXT("%s: it does not float (%.3f)"), *Where, Result.BodyGap), Result.BodyGap < LargestGap);
	Test.TestTrue(FString::Printf(TEXT("%s: its body stays above the ground (%.3f)"), *Where, Result.DeepestBody),
		Result.DeepestBody > -DeepestBody);
	Test.TestTrue(FString::Printf(TEXT("%s: its legs stay above the ground (%.3f)"), *Where, Result.DeepestJoint),
		Result.DeepestJoint > -DeepestJoint);
	Test.TestTrue(FString::Printf(TEXT("%s: no bone stretches (%.3f cm)"), *Where, Result.LargestStretch),
		Result.LargestStretch < 0.1);
	Test.TestTrue(FString::Printf(TEXT("%s: no leg jumps (%.1f)"), *Where, Result.FastestJoint), Result.FastestJoint < FastestJoint);
	Test.TestTrue(FString::Printf(TEXT("%s: its legs curl up (%.2f)"), *Where, Result.Curled), Result.Curled < 0.8);
	Test.TestTrue(FString::Printf(TEXT("%s: it stays with its actor (%.3f cm)"), *Where, Result.LeftBehind), Result.LeftBehind < 0.01);
	if (not Death.bIsSquad)
	{
		// A squad creature is on its way into the ground by then.
		Test.TestTrue(FString::Printf(TEXT("%s: the body comes to rest by itself (%.3f)"), *Where, Result.LastSpeed), Result.LastSpeed < 0.03);
	}
	else
	{
		Test.TestTrue(FString::Printf(TEXT("%s: it is under the ground before it is removed (%.3f)"), *Where, Result.TopWhenRemoved),
			Result.TopWhenRemoved < 0.0);
	}
}

#endif
