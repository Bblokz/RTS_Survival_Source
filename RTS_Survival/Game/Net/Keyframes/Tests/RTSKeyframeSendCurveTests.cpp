// Copyright (C) Bas Blokzijl - All rights reserved.

// QA for FRTSKeyframeSendRules on paths that are not a few straight legs: arcs and zigzags handed out as dense
// points, a path that folds back on itself, and a path that ends where the unit is.
#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "RTS_Survival/Game/Net/Keyframes/RTSKeyframeSendDecision.h"
#include "RTS_Survival/Game/Net/Keyframes/Tests/RTSKeyframeTestHelpers.h"

namespace RTSKeyframeSendCurveTestsPrivate
{
	constexpr double HostTickSeconds = 0.1;
	constexpr int32 NumTicks = 200;
	constexpr double SpeedCmPerSecond = 437.0;
	constexpr int32 NumPointsAhead = 200;
	constexpr double Tolerance = 0.001;
	const FVector Start(1000.0, 2000.0, 0.0);

	/** What twenty seconds of one drive cost and how far the client's copy was off at the host ticks. */
	struct FDriveResult
	{
		int32 NumSends = 0;
		int32 NumKeyframes = 0;
		double MaxPositionErrorCm = 0.0;
		double MaxYawErrorDegrees = 0.0;
	};

	void MeasureTick(const RTSKeyframeTestHelpers::FTestHostSender& Host, const FRTSUnitMoveState& State,
	                 FDriveResult& InOutResult)
	{
		const FRTSMoveSample Client = Host.Record.LastSent.Evaluate(State.TimeSeconds);
		const double YawError = FMath::Abs(FRotator3f::NormalizeAxis(State.YawDegrees - Client.YawDegrees));
		InOutResult.MaxPositionErrorCm = FMath::Max(InOutResult.MaxPositionErrorCm,
		                                            FVector::Dist(Client.Position, State.Position));
		InOutResult.MaxYawErrorDegrees = FMath::Max(InOutResult.MaxYawErrorDegrees, YawError);
		InOutResult.NumSends = Host.NumSends;
		InOutResult.NumKeyframes = Host.NumKeyframesSent;
	}

	/**
	 * A unit that drives a circle around the origin, facing along it, with the circle handed out as a point every
	 * PointSpacingCm. The caller gives no turn rate: all it has is the transform and the path.
	 */
	FDriveResult DriveArc(const double RadiusCm, const double PointSpacingCm, const float MaxTurnRate)
	{
		using namespace RTSKeyframeTestHelpers;
		const double RadiansPerSecond = SpeedCmPerSecond / RadiusCm;
		const double RadiansPerPoint = PointSpacingCm / RadiusCm;
		FTestHostSender Host;
		FDriveResult Result;
		TArray<FVector> PointsAhead;
		for (int32 Tick = 0; Tick <= NumTicks; ++Tick)
		{
			const double Time = Tick * HostTickSeconds;
			const double Angle = RadiansPerSecond * Time;
			const int32 NextPoint = FMath::FloorToInt32(Angle / RadiansPerPoint) + 1;
			PointsAhead.Reset();
			for (int32 Point = NextPoint; Point < NextPoint + NumPointsAhead; ++Point)
			{
				PointsAhead.Add(FVector(RadiusCm * FMath::Cos(Point * RadiansPerPoint),
				                        RadiusCm * FMath::Sin(Point * RadiansPerPoint), 0.0));
			}
			const FVector Position(RadiusCm * FMath::Cos(Angle), RadiusCm * FMath::Sin(Angle), 0.0);
			const FVector Velocity(-SpeedCmPerSecond * FMath::Sin(Angle), SpeedCmPerSecond * FMath::Cos(Angle), 0.0);
			const float TangentYaw = static_cast<float>(FMath::RadiansToDegrees(Angle)) + 90.f;
			FRTSUnitMoveState State = MakeUnitState(Time, Position, TangentYaw, Velocity);
			State.PathPointsAhead = TConstArrayView<FVector>(PointsAhead);
			State.PathSpeedCmPerSecond = static_cast<float>(SpeedCmPerSecond);
			State.MaxTurnRateDegreesPerSecond = MaxTurnRate;
			Host.Tick(State);
			MeasureTick(Host, State, Result);
		}
		return Result;
	}

	FVector GetZigzagPoint(const int32 Index, const double AmplitudeCm, const double StepCm)
	{
		const double Side = (Index % 2 == 1) ? AmplitudeCm : -AmplitudeCm;
		return Start + FVector(StepCm * Index, Side, 0.0);
	}

	/**
	 * A unit that follows a path whose points lie left and right of a straight line in turn (a path over a
	 * coarse grid), keeping its hull along the line.
	 */
	FDriveResult DriveZigzag(const double AmplitudeCm, const double StepCm)
	{
		using namespace RTSKeyframeTestHelpers;
		const double SegmentCm = FMath::Sqrt(StepCm * StepCm + 4.0 * AmplitudeCm * AmplitudeCm);
		FTestHostSender Host;
		FDriveResult Result;
		TArray<FVector> PointsAhead;
		for (int32 Tick = 0; Tick <= NumTicks; ++Tick)
		{
			const double Time = Tick * HostTickSeconds;
			const double Travelled = SpeedCmPerSecond * Time;
			const int32 Segment = FMath::FloorToInt32(Travelled / SegmentCm);
			const double ShareOfSegment = (Travelled - Segment * SegmentCm) / SegmentCm;
			const FVector SegmentStart = GetZigzagPoint(Segment, AmplitudeCm, StepCm);
			const FVector SegmentEnd = GetZigzagPoint(Segment + 1, AmplitudeCm, StepCm);
			PointsAhead.Reset();
			for (int32 Point = Segment + 1; Point <= Segment + NumPointsAhead; ++Point)
			{
				PointsAhead.Add(GetZigzagPoint(Point, AmplitudeCm, StepCm));
			}
			const FVector Velocity = (SegmentEnd - SegmentStart) / SegmentCm * SpeedCmPerSecond;
			FRTSUnitMoveState State = MakeUnitStateWithYawRate(
				Time, SegmentStart + (SegmentEnd - SegmentStart) * ShareOfSegment, 0.f, Velocity, 0.f);
			State.PathPointsAhead = TConstArrayView<FVector>(PointsAhead);
			State.PathSpeedCmPerSecond = static_cast<float>(SpeedCmPerSecond);
			State.bYawFollowsPath = false;
			Host.Tick(State);
			MeasureTick(Host, State, Result);
		}
		return Result;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSKeyframeSendCurvedPathTest, "RTS.Net.Keyframes.SendDecision.CurvedPath",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSKeyframeSendCurvedPathTest::RunTest(const FString& Parameters)
{
	using namespace RTSKeyframeTestHelpers;
	using namespace RTSKeyframeSendCurveTestsPrivate;
	// Twenty seconds (201 ticks) on arcs of 3, 5, 10 and 30 m radius, as points every 25 cm and every 100 cm.
	// A prediction holds four keyframes, so it covers three chords within the position tolerance: the tighter
	// the arc, the shorter the prediction. Measured sends: 23 and 30, 17 and 18, 12 and 11, 6 and 7. A send per
	// tick (201) is what a yaw that turns at the wrong place along the chords costs.
	constexpr int32 NumRadii = 4;
	constexpr int32 NumSpacings = 2;
	constexpr double RadiiCm[NumRadii] = {300.0, 500.0, 1000.0, 3000.0};
	constexpr double SpacingsCm[NumSpacings] = {25.0, 100.0};
	constexpr int32 MaxAllowedSends[NumRadii][NumSpacings] = {{28, 36}, {21, 22}, {15, 14}, {8, 9}};
	constexpr float KnownTurnRate = 180.f;
	constexpr double MaxAllowedYawErrorDegrees = 3.0;
	for (int32 RadiusIndex = 0; RadiusIndex < NumRadii; ++RadiusIndex)
	{
		for (int32 SpacingIndex = 0; SpacingIndex < NumSpacings; ++SpacingIndex)
		{
			const FDriveResult Result = DriveArc(RadiiCm[RadiusIndex], SpacingsCm[SpacingIndex], 0.f);
			// A known turn rate must not turn the bends of an arc into corners with a turn keyframe each.
			const FDriveResult WithTurnRate = DriveArc(RadiiCm[RadiusIndex], SpacingsCm[SpacingIndex], KnownTurnRate);
			const FString Case = FString::Printf(TEXT("Radius %.0f cm, points every %.0f cm"), RadiiCm[RadiusIndex],
			                                     SpacingsCm[SpacingIndex]);
			UE_LOG(LogTemp, Display,
			       TEXT("RTS_NET_KEYFRAME_SEND_CURVED_PATH radius_cm=%.0f spacing_cm=%.0f sends=%d keyframes=%d max_error_cm=%.2f max_yaw_error_deg=%.2f sends_with_turn_rate=%d"),
			       RadiiCm[RadiusIndex], SpacingsCm[SpacingIndex], Result.NumSends, Result.NumKeyframes,
			       Result.MaxPositionErrorCm, Result.MaxYawErrorDegrees, WithTurnRate.NumSends);
			TestAtMost(*this, *(Case + TEXT(": a send per stretch of arc, not per tick")), Result.NumSends,
			           MaxAllowedSends[RadiusIndex][SpacingIndex]);
			TestAtMost(*this, *(Case + TEXT(": the same with a known turn rate")), WithTurnRate.NumSends,
			           MaxAllowedSends[RadiusIndex][SpacingIndex]);
			TestAtMost(*this, *(Case + TEXT(": the client's unit faces along the arc")), Result.MaxYawErrorDegrees,
			           MaxAllowedYawErrorDegrees);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSKeyframeSendZigzagPathTest, "RTS.Net.Keyframes.SendDecision.ZigzagPath",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSKeyframeSendZigzagPathTest::RunTest(const FString& Parameters)
{
	using namespace RTSKeyframeTestHelpers;
	using namespace RTSKeyframeSendCurveTestsPrivate;
	// Points 10 cm left and right of a line, 20 cm apart along it: the path is 1.41 times as long as the line.
	// A stretch that skips such points is timed by the path it skips, so the client's unit moves along the line
	// as fast as the real one does. Timed by the straight line it runs ahead and every tick sends (201 sends).
	constexpr double AmplitudeCm = 10.0;
	constexpr double StepCm = 20.0;
	constexpr int32 MaxAllowedSends = 8;
	constexpr int32 MaxAllowedKeyframes = 30;
	const FDriveResult Result = DriveZigzag(AmplitudeCm, StepCm);
	UE_LOG(LogTemp, Display, TEXT("RTS_NET_KEYFRAME_SEND_ZIGZAG sends=%d keyframes=%d max_error_cm=%.2f"),
	       Result.NumSends, Result.NumKeyframes, Result.MaxPositionErrorCm);
	TestAtMost(*this, TEXT("A zigzag path within tolerance costs a send per prediction length"), Result.NumSends,
	           MaxAllowedSends);
	TestAtMost(*this, TEXT("A zigzag path within tolerance costs few keyframes"), Result.NumKeyframes,
	           MaxAllowedKeyframes);

	// One prediction over the first 59 points: its last keyframe is at the last point, at the time the unit
	// gets there along the zigzag.
	constexpr int32 NumPoints = 59;
	constexpr double Now = 50.0;
	const double SegmentCm = FMath::Sqrt(StepCm * StepCm + 4.0 * AmplitudeCm * AmplitudeCm);
	TArray<FVector> Points;
	for (int32 Point = 1; Point <= NumPoints; ++Point)
	{
		Points.Add(GetZigzagPoint(Point, AmplitudeCm, StepCm));
	}
	FRTSUnitMoveState State = MakeUnitStateWithYawRate(Now, GetZigzagPoint(0, AmplitudeCm, StepCm), 0.f,
	                                                   FVector(SpeedCmPerSecond, 0.0, 0.0), 0.f);
	State.PathPointsAhead = TConstArrayView<FVector>(Points);
	State.PathSpeedCmPerSecond = static_cast<float>(SpeedCmPerSecond);
	State.bYawFollowsPath = false;
	const FRTSMovePrediction Prediction = FRTSKeyframeSendRules::BuildPrediction(State, FRTSKeyframeSendSettings(),
	                                                                             false, 0.f);
	TestNearPosition(*this, TEXT("The prediction ends on the last zigzag point"),
	                 Prediction.Keyframes[Prediction.NumKeyframes - 1].Position, Points.Last(), Tolerance);
	TestNear(*this, TEXT("The unit is predicted there after the time the zigzag takes, not the straight line"),
	         Prediction.GetEndTime(), Now + NumPoints * SegmentCm / SpeedCmPerSecond, Tolerance);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSKeyframeSendPathEndsTest, "RTS.Net.Keyframes.SendDecision.PathEndsOrFoldsBack",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSKeyframeSendPathEndsTest::RunTest(const FString& Parameters)
{
	using namespace RTSKeyframeTestHelpers;
	using namespace RTSKeyframeSendCurveTestsPrivate;
	constexpr double Now = 50.0;
	const FRTSKeyframeSendSettings Settings = FRTSKeyframeSendSettings();
	const FVector Velocity(SpeedCmPerSecond, 0.0, 0.0);

	// A path that goes 5 cm on and comes back to where the unit is: the straight line over it has no length, so
	// the time of the stretch must come from the path. A time of zero made the yaw of its keyframe not a number.
	const TArray<FVector> FoldedPath = {Start + FVector(5.0, 0.0, 0.0), Start};
	FRTSUnitMoveState Folded = MakeUnitState(Now, Start, 0.f, Velocity);
	Folded.PathPointsAhead = TConstArrayView<FVector>(FoldedPath);
	Folded.PathSpeedCmPerSecond = static_cast<float>(SpeedCmPerSecond);
	const FRTSMovePrediction FoldedPrediction = FRTSKeyframeSendRules::BuildPrediction(Folded, Settings, false, 0.f);
	TestEqual(TEXT("A path that folds back onto the unit is two keyframes"), FoldedPrediction.NumKeyframes, 2);
	for (int32 Index = 0; Index < FoldedPrediction.NumKeyframes; ++Index)
	{
		const FRTSMoveKeyframe& Keyframe = FoldedPrediction.Keyframes[Index];
		const bool bIsFinite = FMath::IsFinite(Keyframe.TimeSeconds) && FMath::IsFinite(Keyframe.YawDegrees)
			&& FMath::IsFinite(Keyframe.Position.X) && FMath::IsFinite(Keyframe.Position.Y);
		TestTrue(TEXT("Every keyframe of a folded path is finite"), bIsFinite);
	}
	TestNear(*this, TEXT("The folded stretch takes the time of its 10 cm of path"), FoldedPrediction.GetEndTime(),
	         Now + 10.0 / SpeedCmPerSecond, Tolerance);
	FTestHostSender FoldedHost;
	TestTrue(TEXT("A folded path is sent like any other"), FoldedHost.Tick(Folded));
	TestEqual(TEXT("Nothing of a folded path is refused"), FoldedHost.NumRefused, 0);

	// The unit is on the last point of its path and its velocity has not dropped yet (it brakes over the next
	// ticks). It is predicted to stay, not to drive 17 m on past its goal.
	const TArray<FVector> GoalPath = {Start};
	FRTSUnitMoveState AtGoal = MakeUnitState(Now, Start, 0.f, Velocity);
	AtGoal.PathPointsAhead = TConstArrayView<FVector>(GoalPath);
	AtGoal.PathSpeedCmPerSecond = static_cast<float>(SpeedCmPerSecond);
	const FRTSMovePrediction GoalPrediction = FRTSKeyframeSendRules::BuildPrediction(AtGoal, Settings, false, 0.f);
	TestEqual(TEXT("A unit on its goal that still has speed is two keyframes"), GoalPrediction.NumKeyframes, 2);
	TestNearPosition(*this, TEXT("A unit on its goal is predicted to stay there"), GoalPrediction.Keyframes[1].Position,
	                 Start, Tolerance);
	TestNear(*this, TEXT("The hold lasts a prediction length"), GoalPrediction.GetEndTime(),
	         Now + Settings.MaxPredictionSeconds, Tolerance);

	// The same half a centimetre before the goal: closer than a path point counts.
	const TArray<FVector> NearGoalPath = {Start + FVector(0.5, 0.0, 0.0)};
	AtGoal.PathPointsAhead = TConstArrayView<FVector>(NearGoalPath);
	const FRTSMovePrediction NearGoalPrediction = FRTSKeyframeSendRules::BuildPrediction(AtGoal, Settings, false, 0.f);
	TestNearPosition(*this, TEXT("A unit within a centimetre of its goal is predicted to stay"),
	                 NearGoalPrediction.Keyframes[NearGoalPrediction.NumKeyframes - 1].Position, Start, Tolerance);

	// Without a path a moving unit still goes straight on.
	const FRTSMovePrediction NoPathPrediction = FRTSKeyframeSendRules::BuildPrediction(
		MakeUnitState(Now, Start, 0.f, Velocity), Settings, false, 0.f);
	TestNearPosition(*this, TEXT("Without a path the prediction is straight on along the velocity"),
	                 NoPathPrediction.Keyframes[1].Position, Start + Velocity * Settings.MaxPredictionSeconds, Tolerance);

	// A gentle bend with a known turn rate is steered through: no keyframe for the turn, the yaw at the bend
	// lies halfway between the two headings.
	constexpr float BendDegrees = 20.f;
	constexpr double LegCm = 600.0;
	const double BendRadians = FMath::DegreesToRadians(static_cast<double>(BendDegrees));
	const FVector BendPoint = Start + FVector(LegCm, 0.0, 0.0);
	const TArray<FVector> BendPath = {BendPoint, BendPoint + FVector(LegCm * FMath::Cos(BendRadians),
	                                                                 LegCm * FMath::Sin(BendRadians), 0.0)};
	FRTSUnitMoveState Bending = MakeUnitState(Now, Start, 0.f, FVector(300.0, 0.0, 0.0));
	Bending.PathPointsAhead = TConstArrayView<FVector>(BendPath);
	Bending.PathSpeedCmPerSecond = 300.f;
	Bending.MaxTurnRateDegreesPerSecond = 90.f;
	const FRTSMovePrediction BendPrediction = FRTSKeyframeSendRules::BuildPrediction(Bending, Settings, false, 0.f);
	TestEqual(TEXT("A gentle bend gets no keyframe for the turn"), BendPrediction.NumKeyframes, 3);
	TestNear(*this, TEXT("At a gentle bend the unit faces halfway between the two headings"),
	         BendPrediction.Keyframes[1].YawDegrees, BendDegrees * 0.5, 0.01);
	TestNear(*this, TEXT("After a gentle bend the unit faces along the new heading"),
	         BendPrediction.Keyframes[2].YawDegrees, BendDegrees, 0.01);
	return true;
}

#endif
