// Copyright (C) Bas Blokzijl - All rights reserved.

// RTS.Aircraft.RunwayTakeOff: the kinematic runway take-off (FAircraftRunwayTakeOff) on the Berlin boulevard layout:
// the roll stays on the runway and reaches the lift-off speed at the lift-off point, the climb passes over the Gate
// point, never sinks, keeps its pitch and speed changes smooth, and ends level on the last climb-out point.

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "RTS_Survival/Units/Aircraft/AircraftRunway/AircraftRunwayTakeOff.h"

namespace AircraftRunwayTakeOffTestsPrivate
{
	constexpr EAutomationTestFlags TestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr float StepSeconds = 1.f / 60.f;
	constexpr float CruiseSpeed = 4000.f;
	constexpr float MaxSeconds = 120.f;
	constexpr float PivotHeight = 80.f;
	// Ground Z tolerance during the roll (the runway slopes by 50 cm over 154 m).
	constexpr float RollHeightTolerance = 1.f;
	constexpr float LiftOffSpeedTolerance = 30.f;
	// Distance the climb curve may miss an interior climb-out point by (it is interpolated, not sampled at it).
	constexpr float ClimbPointTolerance = 60.f;
	constexpr float EndTolerance = 5.f;
	constexpr float MaxPitchStepDegrees = 1.5f;
	constexpr float MaxLevelEndPitchDegrees = 3.f;

	FAircraftRunwayTakeOffRoute MakeBerlinRoute()
	{
		FAircraftRunwayTakeOffRoute Route;
		Route.RollStart = FVector(-2210.f, -30170.f, -10.f);
		Route.LiftOff = FVector(-2360.f, -14740.f, -60.f);
		Route.ClimbOutPoints = {FVector(-2420.f, -8260.f, 3300.f), FVector(-2560.f, 1500.f, 4500.f)};
		Route.Tuning.GroundPivotHeight = PivotHeight;
		Route.Tuning.LiftOffSpeedFraction = 0.55f;
		Route.Tuning.ClimbAcceleration = 900.f;
		Route.Tuning.RollPitchDegrees = 8.f;
		return Route;
	}

	/** @return Shortest distance from Point to the polyline of the poses' locations. */
	float GetDistanceToTrack(const TArray<FVector>& Track, const FVector& Point)
	{
		float Best = BIG_NUMBER;
		for (int32 Index = 1; Index < Track.Num(); ++Index)
		{
			const FVector Closest = FMath::ClosestPointOnSegment(Point, Track[Index - 1], Track[Index]);
			Best = FMath::Min(Best, FVector::Dist(Closest, Point));
		}
		return Best;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAircraftRunwayTakeOffBerlinTest, "RTS.Aircraft.RunwayTakeOff.BerlinBoulevard",
                                 AircraftRunwayTakeOffTestsPrivate::TestFlags)

bool FAircraftRunwayTakeOffBerlinTest::RunTest(const FString& Parameters)
{
	using namespace AircraftRunwayTakeOffTestsPrivate;
	const FAircraftRunwayTakeOffRoute Route = MakeBerlinRoute();
	FAircraftRunwayTakeOff TakeOff;
	if (not TestTrue(TEXT("starts"), TakeOff.Start(Route, CruiseSpeed)))
	{
		return false;
	}
	TestEqual(TEXT("start pose on the roll start"), TakeOff.GetStartPose().Location,
	          Route.RollStart + FVector(0.f, 0.f, PivotHeight), 0.1f);

	TArray<FVector> Track;
	float Seconds = 0.f;
	float LiftOffSpeed = -1.f;
	float WorstRollHeightError = 0.f;
	float LowestClimbZStep = 0.f;
	float LargestPitchStep = 0.f;
	float PreviousPitch = Route.Tuning.RollPitchDegrees;
	float PreviousZ = -BIG_NUMBER;
	float PreviousSpeed = 0.f;
	bool bSpeedDropped = false;
	FAircraftRunwayTakeOffPose Pose;
	const FVector RollVector = Route.LiftOff - Route.RollStart;
	while (TakeOff.GetIsActive() && Seconds < MaxSeconds)
	{
		const EAircraftRunwayTakeOffPhase PhaseBefore = TakeOff.GetPhase();
		Pose = TakeOff.Tick(StepSeconds);
		Seconds += StepSeconds;
		Track.Add(Pose.Location);
		bSpeedDropped |= Pose.Speed + KINDA_SMALL_NUMBER < PreviousSpeed;
		PreviousSpeed = Pose.Speed;
		LargestPitchStep = FMath::Max(LargestPitchStep, FMath::Abs(Pose.Rotation.Pitch - PreviousPitch));
		PreviousPitch = Pose.Rotation.Pitch;
		if (TakeOff.GetPhase() == EAircraftRunwayTakeOffPhase::Rolling)
		{
			const float Along = FVector::DotProduct(Pose.Location - Route.RollStart, RollVector.GetSafeNormal());
			const FVector OnRunway = Route.RollStart + RollVector.GetSafeNormal() * Along
				+ FVector(0.f, 0.f, PivotHeight);
			WorstRollHeightError = FMath::Max(WorstRollHeightError, FVector::Dist(OnRunway, Pose.Location));
			continue;
		}
		if (PhaseBefore == EAircraftRunwayTakeOffPhase::Rolling)
		{
			LiftOffSpeed = Pose.Speed;
		}
		if (PreviousZ > -BIG_NUMBER)
		{
			LowestClimbZStep = FMath::Min(LowestClimbZStep, Pose.Location.Z - PreviousZ);
		}
		PreviousZ = Pose.Location.Z;
	}
	AddInfo(FString::Printf(TEXT("take-off %.1f s, lift-off speed %.0f, climb %.0f cm, end %s pitch %.1f"), Seconds,
	                        LiftOffSpeed, TakeOff.GetClimbLength(), *Pose.Location.ToCompactString(),
	                        Pose.Rotation.Pitch));

	TestEqual(TEXT("finished"), static_cast<int32>(TakeOff.GetPhase()),
	          static_cast<int32>(EAircraftRunwayTakeOffPhase::Finished));
	TestTrue(TEXT("roll stays on the runway"), WorstRollHeightError <= RollHeightTolerance);
	TestEqual(TEXT("lift-off speed"), LiftOffSpeed, CruiseSpeed * Route.Tuning.LiftOffSpeedFraction,
	          LiftOffSpeedTolerance);
	TestTrue(TEXT("never sinks in the climb"), LowestClimbZStep >= -KINDA_SMALL_NUMBER);
	TestFalse(TEXT("speed never drops"), bSpeedDropped);
	TestTrue(FString::Printf(TEXT("smooth pitch (largest step %.2f)"), LargestPitchStep),
	         LargestPitchStep <= MaxPitchStepDegrees);
	TestTrue(TEXT("passes over the Gate point"),
	         GetDistanceToTrack(Track, Route.ClimbOutPoints[0]) <= ClimbPointTolerance);
	TestEqual(TEXT("ends on the last climb-out point"), Pose.Location, Route.ClimbOutPoints.Last(), EndTolerance);
	TestTrue(TEXT("ends level"), FMath::Abs(Pose.Rotation.Pitch) <= MaxLevelEndPitchDegrees);
	TestTrue(TEXT("ends at cruise speed or still accelerating"), Pose.Speed <= CruiseSpeed + KINDA_SMALL_NUMBER);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAircraftRunwayTakeOffRejectsBadRouteTest,
                                 "RTS.Aircraft.RunwayTakeOff.RejectsBadRoute",
                                 AircraftRunwayTakeOffTestsPrivate::TestFlags)

bool FAircraftRunwayTakeOffRejectsBadRouteTest::RunTest(const FString& Parameters)
{
	using namespace AircraftRunwayTakeOffTestsPrivate;
	FAircraftRunwayTakeOffRoute NoClimb = MakeBerlinRoute();
	NoClimb.ClimbOutPoints.Reset();
	FAircraftRunwayTakeOff TakeOff;
	TestFalse(TEXT("no climb-out points"), TakeOff.Start(NoClimb, CruiseSpeed));
	TestFalse(TEXT("inactive after a refused start"), TakeOff.GetIsActive());
	FAircraftRunwayTakeOffRoute NoRoll = MakeBerlinRoute();
	NoRoll.LiftOff = NoRoll.RollStart;
	TestFalse(TEXT("no roll"), TakeOff.Start(NoRoll, CruiseSpeed));
	return true;
}

#endif
