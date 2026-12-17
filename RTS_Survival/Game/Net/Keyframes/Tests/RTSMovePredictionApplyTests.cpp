// Copyright (C) Bas Blokzijl - All rights reserved.

// QA for FRTSMoveTimeline::ApplyPrediction: what is drawn stays as drawn, a refused prediction changes nothing,
// late predictions are ignored, a teleport starts afresh and a full timeline says when a drop hurts.
#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include <limits>

#include "Misc/AutomationTest.h"
#include "RTS_Survival/Game/Net/Keyframes/RTSMoveTimeline.h"
#include "RTS_Survival/Game/Net/Keyframes/Tests/RTSKeyframeTestHelpers.h"

namespace RTSMovePredictionApplyTestsPrivate
{
	constexpr double Tolerance = 0.001;
	constexpr double SpeedCmPerSecond = 100.0;

	/** A unit predicted to drive along X at the test speed from time zero for four seconds. */
	FRTSMoveTimeline MakeDrivingTimeline()
	{
		FRTSMoveTimeline Timeline;
		Timeline.AddKeyframe(RTSKeyframeTestHelpers::MakeKeyframe(0.0, FVector::ZeroVector, 0.f));
		Timeline.AddKeyframe(RTSKeyframeTestHelpers::MakeKeyframe(4.0, FVector(400.0, 0.0, 0.0), 0.f));
		return Timeline;
	}

	FRTSMovePrediction MakePrediction(const uint16 Sequence, const FRTSMoveKeyframe& First)
	{
		FRTSMovePrediction Prediction;
		Prediction.Sequence = Sequence;
		Prediction.AddKeyframe(First);
		return Prediction;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSMoveTimelineKeepsDrawnPastTest,
                                 "RTS.Net.Keyframes.MoveTimeline.CorrectionKeepsDrawnPast",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSMoveTimelineKeepsDrawnPastTest::RunTest(const FString& Parameters)
{
	using namespace RTSKeyframeTestHelpers;
	using namespace RTSMovePredictionApplyTestsPrivate;
	// The client draws at 1.0 s: the unit at X 100. A correction from 1.15 s arrives: the unit is 30 cm aside there.
	constexpr double RenderTime = 1.0;
	FRTSMoveTimeline Timeline = MakeDrivingTimeline();
	FRTSMovePrediction Correction = MakePrediction(1, MakeKeyframe(1.15, FVector(115.0, 30.0, 0.0), 0.f));
	Correction.AddKeyframe(MakeKeyframe(5.15, FVector(515.0, 30.0, 0.0), 0.f));
	TestTrue(TEXT("The correction is taken over"),
	         Timeline.ApplyPrediction(Correction, RenderTime) == ERTSPredictionApplyResult::Applied);
	TestNearPosition(*this, TEXT("What is drawn now stays where it was drawn"), Timeline.Evaluate(RenderTime).Position,
	                 FVector(100.0, 0.0, 0.0), Tolerance);
	TestNearPosition(*this, TEXT("What was drawn before stays as well"), Timeline.Evaluate(0.5).Position,
	                 FVector(50.0, 0.0, 0.0), Tolerance);
	TestNearPosition(*this, TEXT("From the drawn moment the unit bends towards the correction"),
	                 Timeline.Evaluate(1.075).Position, FVector(107.5, 15.0, 0.0), Tolerance);
	TestNearPosition(*this, TEXT("At the correction's time the unit is on the correction"),
	                 Timeline.Evaluate(1.15).Position, FVector(115.0, 30.0, 0.0), Tolerance);

	// The client's prediction ran out: it holds the unit at X 100 and draws at 2.0 s. A prediction from 2.15 s on
	// must not move the held unit in the frame it arrives.
	FRTSMoveTimeline HeldTimeline;
	HeldTimeline.AddKeyframe(MakeKeyframe(0.0, FVector::ZeroVector, 0.f));
	HeldTimeline.AddKeyframe(MakeKeyframe(1.0, FVector(100.0, 0.0, 0.0), 0.f));
	constexpr double HeldRenderTime = 2.0;
	HeldTimeline.ApplyPrediction(MakePrediction(1, MakeKeyframe(2.15, FVector(215.0, 0.0, 0.0), 0.f)), HeldRenderTime);
	TestNearPosition(*this, TEXT("A held unit stays where it is held when new data for later arrives"),
	                 HeldTimeline.Evaluate(HeldRenderTime).Position, FVector(100.0, 0.0, 0.0), Tolerance);
	TestNearPosition(*this, TEXT("A held unit catches up to the new data"), HeldTimeline.Evaluate(2.15).Position,
	                 FVector(215.0, 0.0, 0.0), Tolerance);

	// The drawn segment ends before the correction: nothing needs pinning.
	FRTSMoveTimeline EarlyTimeline;
	EarlyTimeline.AddKeyframe(MakeKeyframe(0.0, FVector::ZeroVector, 0.f));
	EarlyTimeline.AddKeyframe(MakeKeyframe(1.0, FVector(100.0, 0.0, 0.0), 0.f));
	EarlyTimeline.AddKeyframe(MakeKeyframe(2.0, FVector(200.0, 0.0, 0.0), 0.f));
	EarlyTimeline.ApplyPrediction(MakePrediction(1, MakeKeyframe(1.5, FVector(150.0, 40.0, 0.0), 0.f)), 0.5);
	TestEqual(TEXT("A correction after the drawn segment adds no keyframe for the drawn moment"),
	          EarlyTimeline.GetNumKeyframes(), 3);

	// The host's own copy draws nothing: the correction counts from its own time, nothing is pinned or blended.
	FRTSMoveTimeline HostCopy = MakeDrivingTimeline();
	TestTrue(TEXT("The host's copy takes the correction over"),
	         HostCopy.ApplySentPrediction(Correction) == ERTSPredictionApplyResult::Applied);
	TestEqual(TEXT("The host's copy holds what was sent and nothing else"), HostCopy.GetNumKeyframes(), 3);
	TestNearPosition(*this, TEXT("The host's copy jumps to the correction at its time"),
	                 HostCopy.Evaluate(1.15).Position, FVector(115.0, 30.0, 0.0), Tolerance);
	// No pin: the keyframe before the correction is the one at 0 s, so the copy runs straight from there to the
	// correction. The host only reads its copy at or after the time of the last prediction sent.
	TestNearPosition(*this, TEXT("The host's copy has no pin between its last keyframe and the correction"),
	                 HostCopy.Evaluate(1.075).Position, FVector(107.5, 30.0 * 1.075 / 1.15, 0.0), Tolerance);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSMoveTimelineHighRateCorrectionsTest,
                                 "RTS.Net.Keyframes.MoveTimeline.HighRateCorrectionsKeepHistory",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSMoveTimelineHighRateCorrectionsTest::RunTest(const FString& Parameters)
{
	using namespace RTSKeyframeTestHelpers;
	using namespace RTSMovePredictionApplyTestsPrivate;
	// A unit on a circle gets a prediction every frame at 60 Hz: where it is and where it would go straight on.
	// Every one bends the path, so a keyframe pinned at the wrong place or a dropped one moves the drawn unit off
	// the circle. The client draws 0.12 s behind: the keyframes between the drawn moment and now pile up, and the
	// one the drawn segment starts on must survive.
	constexpr int32 FramesPerSecond = 60;
	constexpr int32 NumFrames = 180;
	constexpr double RenderDelaySeconds = 0.12;
	constexpr double PruneMarginSeconds = 0.05;
	constexpr double PredictionSeconds = 4.0;
	constexpr double FirstCheckedRenderTime = 0.01;
	constexpr double RadiusCm = 500.0;
	constexpr double CircleSpeedCmPerSecond = 437.0;
	// Measured 0.008 cm: the drawn path is made of chords that each last one frame.
	constexpr double MaxOffCircleCm = 0.1;
	const double RadiansPerSecond = CircleSpeedCmPerSecond / RadiusCm;
	FRTSMoveTimeline Timeline;
	double WorstOffCircleCm = 0.0;
	for (int32 Frame = 0; Frame <= NumFrames; ++Frame)
	{
		const double Now = static_cast<double>(Frame) / FramesPerSecond;
		const double RenderTime = Now - RenderDelaySeconds;
		const FVector OnCircle(RadiusCm * FMath::Cos(RadiansPerSecond * Now), RadiusCm * FMath::Sin(RadiansPerSecond * Now), 0.0);
		const FVector Velocity(-CircleSpeedCmPerSecond * FMath::Sin(RadiansPerSecond * Now),
		                       CircleSpeedCmPerSecond * FMath::Cos(RadiansPerSecond * Now), 0.0);
		FRTSMovePrediction Prediction = MakePrediction(static_cast<uint16>(Frame), MakeKeyframe(Now, OnCircle, 0.f));
		Prediction.AddKeyframe(MakeKeyframe(Now + PredictionSeconds, OnCircle + Velocity * PredictionSeconds, 0.f));
		const ERTSPredictionApplyResult Result = Timeline.ApplyPrediction(Prediction, RenderTime);
		if (Result != ERTSPredictionApplyResult::Applied)
		{
			AddError(FString::Printf(TEXT("Frame %d: a prediction per frame fits without dropping what is drawn"),
			                         Frame));
		}
		if (RenderTime < FirstCheckedRenderTime)
		{
			continue;
		}
		const FRTSMoveSample Drawn = Timeline.Evaluate(RenderTime);
		if (Drawn.bIsBeforeFirst || Drawn.bIsPastLast)
		{
			AddError(FString::Printf(TEXT("Frame %d: the drawn moment lost its keyframes"), Frame));
		}
		const FVector TruePosition(RadiusCm * FMath::Cos(RadiansPerSecond * RenderTime),
		                           RadiusCm * FMath::Sin(RadiansPerSecond * RenderTime), 0.0);
		WorstOffCircleCm = FMath::Max(WorstOffCircleCm, FVector::Dist(Drawn.Position, TruePosition));
		Timeline.PruneOlderThan(RenderTime, PruneMarginSeconds);
	}
	TestAtMost(*this, TEXT("With a correction per frame the drawn unit stays on the circle"), WorstOffCircleCm,
	           MaxOffCircleCm);

	// A client that stopped drawing while predictions keep coming: the timeline fills up, and from then on every
	// prediction costs the keyframe the drawn moment needs. That is reported, not hidden.
	constexpr double StuckRenderTime = 0.0;
	constexpr double FirstTime = 1.0;
	constexpr double StepSeconds = 0.01;
	FRTSMoveTimeline StuckTimeline;
	for (int32 Index = 0; Index < FRTSMoveTimeline::Capacity; ++Index)
	{
		const double Time = FirstTime + Index * StepSeconds;
		const ERTSPredictionApplyResult Result = StuckTimeline.ApplyPrediction(
			MakePrediction(static_cast<uint16>(Index), MakeKeyframe(Time, FVector(Time, 0.0, 0.0), 0.f)),
			StuckRenderTime);
		TestTrue(TEXT("While there is room nothing is dropped"), Result == ERTSPredictionApplyResult::Applied);
	}
	const double OverflowTime = FirstTime + FRTSMoveTimeline::Capacity * StepSeconds;
	const ERTSPredictionApplyResult Overflow = StuckTimeline.ApplyPrediction(
		MakePrediction(static_cast<uint16>(FRTSMoveTimeline::Capacity),
		               MakeKeyframe(OverflowTime, FVector(OverflowTime, 0.0, 0.0), 0.f)),
		StuckRenderTime);
	TestTrue(TEXT("Dropping a keyframe the drawn moment needs is reported as such"),
	         Overflow == ERTSPredictionApplyResult::AppliedDroppedNeeded);
	TestNear(*this, TEXT("The newest data is held all the same"), StuckTimeline.GetLastTime(), OverflowTime,
	         Tolerance);

	// The same with a timeline that was never told what is drawn: an ordinary drop of the oldest.
	FRTSMoveTimeline UntoldTimeline;
	ERTSKeyframeAddResult LastAdd = ERTSKeyframeAddResult::Added;
	for (int32 Index = 0; Index <= FRTSMoveTimeline::Capacity; ++Index)
	{
		LastAdd = UntoldTimeline.AddKeyframe(MakeKeyframe(FirstTime + Index * StepSeconds, FVector::ZeroVector, 0.f));
	}
	TestTrue(TEXT("Without a drawn moment a full timeline drops its oldest keyframe"),
	         LastAdd == ERTSKeyframeAddResult::AddedDroppedOldest);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSMoveTimelineApplyAtomicTest, "RTS.Net.Keyframes.MoveTimeline.ApplyPredictionAtomic",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSMoveTimelineApplyAtomicTest::RunTest(const FString& Parameters)
{
	using namespace RTSKeyframeTestHelpers;
	using namespace RTSMovePredictionApplyTestsPrivate;
	constexpr double RenderTime = 0.5;
	const FVector ExpectedAtThree(300.0, 0.0, 0.0);
	FRTSMoveTimeline Timeline = MakeDrivingTimeline();

	// The first keyframe is fine, the second is not a number: nothing of the prediction may be taken over.
	FRTSMovePrediction HalfBroken = MakePrediction(1, MakeKeyframe(1.5, FVector(150.0, 90.0, 0.0), 0.f));
	HalfBroken.AddKeyframe(MakeKeyframe(5.5, FVector(std::numeric_limits<double>::quiet_NaN(), 0.0, 0.0), 0.f));
	TestTrue(TEXT("A prediction with a keyframe that is not finite is refused"),
	         Timeline.ApplyPrediction(HalfBroken, RenderTime) == ERTSPredictionApplyResult::RejectedInvalid);
	TestEqual(TEXT("A refused prediction leaves the keyframes alone"), Timeline.GetNumKeyframes(), 2);
	TestNearPosition(*this, TEXT("A refused prediction leaves the drawn path alone"), Timeline.Evaluate(3.0).Position,
	                 ExpectedAtThree, Tolerance);

	// Keyframes that run back in time.
	FRTSMovePrediction BackInTime = MakePrediction(2, MakeKeyframe(2.0, FVector(200.0, 90.0, 0.0), 0.f));
	BackInTime.AddKeyframe(MakeKeyframe(1.0, FVector(100.0, 90.0, 0.0), 0.f));
	TestTrue(TEXT("A prediction whose keyframes run back in time is refused"),
	         Timeline.ApplyPrediction(BackInTime, RenderTime) == ERTSPredictionApplyResult::RejectedInvalid);
	TestNearPosition(*this, TEXT("It leaves the drawn path alone too"), Timeline.Evaluate(3.0).Position,
	                 ExpectedAtThree, Tolerance);

	// A count that cannot be: more keyframes than a prediction holds.
	FRTSMovePrediction TooMany = MakePrediction(3, MakeKeyframe(1.0, FVector(100.0, 90.0, 0.0), 0.f));
	TooMany.NumKeyframes = FRTSMovePrediction::MaxKeyframes + 1;
	TestTrue(TEXT("A prediction with an impossible keyframe count is refused"),
	         Timeline.ApplyPrediction(TooMany, RenderTime) == ERTSPredictionApplyResult::RejectedInvalid);
	TestEqual(TEXT("Refused predictions never changed the keyframes"), Timeline.GetNumKeyframes(), 2);

	// A refused prediction does not use up its sequence number: the same number with good data is taken over.
	TestTrue(TEXT("After refused predictions a good one with the same number is taken over"),
	         Timeline.ApplyPrediction(MakePrediction(1, MakeKeyframe(1.5, FVector(150.0, 0.0, 0.0), 0.f)), RenderTime)
	         == ERTSPredictionApplyResult::Applied);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSMoveTimelineOutOfOrderTest, "RTS.Net.Keyframes.MoveTimeline.OutOfOrderPrediction",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSMoveTimelineOutOfOrderTest::RunTest(const FString& Parameters)
{
	using namespace RTSKeyframeTestHelpers;
	using namespace RTSMovePredictionApplyTestsPrivate;
	constexpr double RenderTime = 0.5;
	const FVector NewerPosition(100.0, 50.0, 0.0);
	FRTSMoveTimeline Timeline;
	// Number 5 was sent after number 4 but overtook it.
	Timeline.ApplyPrediction(MakePrediction(5, MakeKeyframe(1.0, NewerPosition, 0.f)), RenderTime);
	const ERTSPredictionApplyResult Late = Timeline.ApplyPrediction(
		MakePrediction(4, MakeKeyframe(0.9, FVector(90.0, -400.0, 0.0), 0.f)), RenderTime);
	TestTrue(TEXT("A prediction older than the last one taken over is ignored"),
	         Late == ERTSPredictionApplyResult::IgnoredStale);
	TestEqual(TEXT("An ignored prediction adds nothing"), Timeline.GetNumKeyframes(), 1);
	TestNearPosition(*this, TEXT("An ignored prediction does not pull the unit back"), Timeline.Evaluate(2.0).Position,
	                 NewerPosition, Tolerance);
	TestTrue(TEXT("The same prediction twice is ignored the second time"),
	         Timeline.ApplyPrediction(MakePrediction(5, MakeKeyframe(1.0, FVector::ZeroVector, 0.f)), RenderTime)
	         == ERTSPredictionApplyResult::IgnoredStale);
	TestTrue(TEXT("The next number is taken over"),
	         Timeline.ApplyPrediction(MakePrediction(6, MakeKeyframe(1.1, NewerPosition, 0.f)), RenderTime)
	         == ERTSPredictionApplyResult::Applied);

	// The numbers wrap at 65536: 0 comes after 65535.
	constexpr uint16 LastNumber = 65535;
	constexpr uint16 SecondLastNumber = 65534;
	FRTSMoveTimeline WrapTimeline;
	WrapTimeline.ApplyPrediction(MakePrediction(LastNumber, MakeKeyframe(1.0, NewerPosition, 0.f)), RenderTime);
	TestTrue(TEXT("Number 0 after 65535 is newer"),
	         WrapTimeline.ApplyPrediction(MakePrediction(0, MakeKeyframe(1.1, NewerPosition, 0.f)), RenderTime)
	         == ERTSPredictionApplyResult::Applied);
	TestTrue(TEXT("Number 65534 after 0 is older"),
	         WrapTimeline.ApplyPrediction(MakePrediction(SecondLastNumber, MakeKeyframe(1.2, NewerPosition, 0.f)),
	                                      RenderTime)
	         == ERTSPredictionApplyResult::IgnoredStale);
	TestTrue(TEXT("3 is newer than 65530"), FRTSMoveTimeline::GetIsSequenceNewer(3, 65530));
	TestFalse(TEXT("65530 is not newer than 3"), FRTSMoveTimeline::GetIsSequenceNewer(65530, 3));
	TestFalse(TEXT("A number is not newer than itself"), FRTSMoveTimeline::GetIsSequenceNewer(77, 77));

	// Reset forgets the last number: the unit left vision and comes back with whatever number is next.
	WrapTimeline.Reset();
	TestTrue(TEXT("After Reset any number is taken over"),
	         WrapTimeline.ApplyPrediction(MakePrediction(100, MakeKeyframe(1.0, NewerPosition, 0.f)), RenderTime)
	         == ERTSPredictionApplyResult::Applied);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSMoveTimelineTeleportTest, "RTS.Net.Keyframes.MoveTimeline.TeleportResets",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSMoveTimelineTeleportTest::RunTest(const FString& Parameters)
{
	using namespace RTSKeyframeTestHelpers;
	using namespace RTSMovePredictionApplyTestsPrivate;
	constexpr double RenderTime = 1.0;
	constexpr double TeleportTime = 1.2;
	const FVector FarAway(5000.0, 3000.0, 0.0);
	FRTSMoveTimeline Timeline = MakeDrivingTimeline();
	FRTSMovePrediction Teleport = MakePrediction(1, MakeKeyframe(TeleportTime, FarAway, 90.f));
	Teleport.bIsTeleport = true;
	TestTrue(TEXT("A teleport is taken over"),
	         Timeline.ApplyPrediction(Teleport, RenderTime) == ERTSPredictionApplyResult::Applied);
	TestEqual(TEXT("A teleport leaves only its own keyframes"), Timeline.GetNumKeyframes(), 1);
	// Halfway between the drawn moment and the teleport the unit is not somewhere between the two places.
	const FRTSMoveSample Between = Timeline.Evaluate(1.1);
	TestNearPosition(*this, TEXT("Nothing is interpolated across a teleport"), Between.Position, FarAway, Tolerance);
	TestTrue(TEXT("Before the teleport's time the timeline says it has nothing older"), Between.bIsBeforeFirst);

	// The same data without the flag is a correction: the unit is drawn on its way there.
	FRTSMoveTimeline Corrected = MakeDrivingTimeline();
	Teleport.bIsTeleport = false;
	Corrected.ApplyPrediction(Teleport, RenderTime);
	const FVector Halfway = (FVector(100.0, 0.0, 0.0) + FarAway) * 0.5;
	TestNearPosition(*this, TEXT("Without the flag the unit is interpolated to the new place"),
	                 Corrected.Evaluate(1.1).Position, Halfway, Tolerance);
	return true;
}

#endif
