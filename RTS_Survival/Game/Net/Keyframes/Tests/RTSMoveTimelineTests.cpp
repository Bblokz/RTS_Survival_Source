// Copyright (C) Bas Blokzijl - All rights reserved.

// QA for FRTSMoveTimeline: interpolation, holding at both ends, corrections, the ring, pruning and refused adds.
#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include <limits>

#include "Misc/AutomationTest.h"
#include "RTS_Survival/Game/Net/Keyframes/RTSMoveTimeline.h"
#include "RTS_Survival/Game/Net/Keyframes/Tests/RTSKeyframeTestHelpers.h"

namespace RTSMoveTimelineTestsPrivate
{
	constexpr double Tolerance = 0.001;

	/** Keyframes at 1, 2, 3 ... seconds, 100 cm apart along X, yaw 10 degrees further each. */
	FRTSMoveKeyframe MakeLineKeyframe(const int32 Second)
	{
		return RTSKeyframeTestHelpers::MakeKeyframe(static_cast<double>(Second),
		                                            FVector(100.0 * Second, 0.0, 0.0), 10.f * Second);
	}

	FRTSMoveTimeline MakeLineTimeline(const int32 NumKeyframes)
	{
		FRTSMoveTimeline Timeline;
		for (int32 Second = 1; Second <= NumKeyframes; ++Second)
		{
			Timeline.AddKeyframe(MakeLineKeyframe(Second));
		}
		return Timeline;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSMoveTimelineMidpointTest, "RTS.Net.Keyframes.MoveTimeline.Midpoint",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSMoveTimelineMidpointTest::RunTest(const FString& Parameters)
{
	using namespace RTSKeyframeTestHelpers;
	using namespace RTSMoveTimelineTestsPrivate;
	FRTSMoveTimeline Timeline;
	TestFalse(TEXT("An empty timeline has no sample"), Timeline.Evaluate(1.0).bIsValid);

	Timeline.AddKeyframe(MakeKeyframe(10.0, FVector(0.0, 0.0, 0.0), 0.f));
	Timeline.AddKeyframe(MakeKeyframe(12.0, FVector(200.0, 100.0, 40.0), 90.f));
	Timeline.AddKeyframe(MakeKeyframe(13.0, FVector(200.0, 400.0, 40.0), 90.f));

	const FRTSMoveSample Middle = Timeline.Evaluate(11.0);
	TestTrue(TEXT("A sample between keyframes is valid"), Middle.bIsValid);
	TestFalse(TEXT("A sample between keyframes is not before the first"), Middle.bIsBeforeFirst);
	TestFalse(TEXT("A sample between keyframes is not past the last"), Middle.bIsPastLast);
	TestNearPosition(*this, TEXT("Halfway in time is halfway in place"), Middle.Position,
	                 FVector(100.0, 50.0, 20.0), Tolerance);
	TestNear(*this, TEXT("Halfway in time is halfway in yaw"), Middle.YawDegrees, 45.0, Tolerance);
	TestNearPosition(*this, TEXT("Velocity is the segment over its duration"), Middle.Velocity,
	                 FVector(100.0, 50.0, 20.0), Tolerance);
	TestNear(*this, TEXT("Yaw rate is the turn over the duration"), Middle.YawRateDegreesPerSecond, 45.0,
	         Tolerance);

	const FRTSMoveSample Quarter = Timeline.Evaluate(12.25);
	TestNearPosition(*this, TEXT("A quarter into the second segment"), Quarter.Position,
	                 FVector(200.0, 175.0, 40.0), Tolerance);
	TestNearPosition(*this, TEXT("The second segment has its own velocity"), Quarter.Velocity,
	                 FVector(0.0, 300.0, 0.0), Tolerance);

	const FRTSMoveSample OnKeyframe = Timeline.Evaluate(12.0);
	TestNearPosition(*this, TEXT("On a keyframe the keyframe's position"), OnKeyframe.Position,
	                 FVector(200.0, 100.0, 40.0), Tolerance);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSMoveTimelineYawWrapTest, "RTS.Net.Keyframes.MoveTimeline.YawWrap",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSMoveTimelineYawWrapTest::RunTest(const FString& Parameters)
{
	using namespace RTSKeyframeTestHelpers;
	using namespace RTSMoveTimelineTestsPrivate;
	FRTSMoveTimeline Timeline;
	Timeline.AddKeyframe(MakeKeyframe(0.0, FVector::ZeroVector, 350.f));
	Timeline.AddKeyframe(MakeKeyframe(2.0, FVector::ZeroVector, 10.f));
	// The same turn back, written with angles several turns apart.
	Timeline.AddKeyframe(MakeKeyframe(4.0, FVector::ZeroVector, -730.f));

	TestNear(*this, TEXT("350 to 10 passes 355 a quarter in"), Timeline.Evaluate(0.5).YawDegrees, -5.0, Tolerance);
	TestNear(*this, TEXT("350 to 10 passes 0 halfway"), Timeline.Evaluate(1.0).YawDegrees, 0.0, Tolerance);
	TestNear(*this, TEXT("350 to 10 passes 5 three quarters in"), Timeline.Evaluate(1.5).YawDegrees, 5.0,
	         Tolerance);
	TestNear(*this, TEXT("350 to 10 turns 10 degrees per second"),
	         Timeline.Evaluate(1.0).YawRateDegreesPerSecond, 10.0, Tolerance);
	TestNear(*this, TEXT("10 to -730 (which is -10) passes 0 halfway"), Timeline.Evaluate(3.0).YawDegrees, 0.0,
	         Tolerance);
	TestNear(*this, TEXT("10 to -730 turns back 10 degrees per second"),
	         Timeline.Evaluate(3.0).YawRateDegreesPerSecond, -10.0, Tolerance);
	TestNear(*this, TEXT("A held yaw is given in -180..180"), Timeline.Evaluate(9.0).YawDegrees, -10.0, Tolerance);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSMoveTimelineHoldAndClampTest, "RTS.Net.Keyframes.MoveTimeline.HoldAndClamp",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSMoveTimelineHoldAndClampTest::RunTest(const FString& Parameters)
{
	using namespace RTSKeyframeTestHelpers;
	using namespace RTSMoveTimelineTestsPrivate;
	const FRTSMoveTimeline Timeline = MakeLineTimeline(3);

	const FRTSMoveSample Before = Timeline.Evaluate(0.25);
	TestTrue(TEXT("Before the first keyframe is flagged"), Before.bIsBeforeFirst);
	TestFalse(TEXT("Before the first keyframe is not past the last"), Before.bIsPastLast);
	TestNearPosition(*this, TEXT("Before the first keyframe the first position"), Before.Position,
	                 FVector(100.0, 0.0, 0.0), Tolerance);
	TestNearPosition(*this, TEXT("Before the first keyframe nothing moves"), Before.Velocity, FVector::ZeroVector,
	                 Tolerance);

	const FRTSMoveSample After = Timeline.Evaluate(7.5);
	TestTrue(TEXT("After the last keyframe is flagged"), After.bIsPastLast);
	TestFalse(TEXT("After the last keyframe is not before the first"), After.bIsBeforeFirst);
	TestNearPosition(*this, TEXT("After the last keyframe the last position is held, not moved on"),
	                 After.Position, FVector(300.0, 0.0, 0.0), Tolerance);
	TestNear(*this, TEXT("After the last keyframe the last yaw is held"), After.YawDegrees, 30.0, Tolerance);
	TestNearPosition(*this, TEXT("A held unit has no velocity"), After.Velocity, FVector::ZeroVector, Tolerance);

	const FRTSMoveSample OnLast = Timeline.Evaluate(3.0);
	TestFalse(TEXT("Exactly on the last keyframe is not past it"), OnLast.bIsPastLast);
	TestNearPosition(*this, TEXT("Exactly on the last keyframe its position"), OnLast.Position,
	                 FVector(300.0, 0.0, 0.0), Tolerance);
	TestFalse(TEXT("Exactly on the first keyframe is not before it"), Timeline.Evaluate(1.0).bIsBeforeFirst);

	FRTSMoveTimeline Single;
	Single.AddKeyframe(MakeLineKeyframe(5));
	TestTrue(TEXT("One keyframe: earlier is before the first"), Single.Evaluate(4.0).bIsBeforeFirst);
	TestTrue(TEXT("One keyframe: later is past the last"), Single.Evaluate(6.0).bIsPastLast);
	TestNearPosition(*this, TEXT("One keyframe: always its position"), Single.Evaluate(6.0).Position,
	                 FVector(500.0, 0.0, 0.0), Tolerance);
	TestFalse(TEXT("A moment that is not a number has no sample"),
	          Timeline.Evaluate(std::numeric_limits<double>::quiet_NaN()).bIsValid);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSMoveTimelineCorrectionTest, "RTS.Net.Keyframes.MoveTimeline.Correction",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSMoveTimelineCorrectionTest::RunTest(const FString& Parameters)
{
	using namespace RTSKeyframeTestHelpers;
	using namespace RTSMoveTimelineTestsPrivate;
	FRTSMoveTimeline Timeline = MakeLineTimeline(5);

	// The host changed its mind at 2.5 s: the keyframes at 3, 4 and 5 s go, the ones at 1 and 2 s stay.
	const ERTSKeyframeAddResult Result = Timeline.CorrectFrom(MakeKeyframe(2.5, FVector(250.0, 80.0, 0.0), 25.f));
	TestTrue(TEXT("A correction is stored"), GetWasStored(Result));
	TestEqual(TEXT("A correction drops every keyframe at or after its time"), Timeline.GetNumKeyframes(), 3);
	TestNear(*this, TEXT("The correction is the newest keyframe"), Timeline.GetLastTime(), 2.5, Tolerance);
	TestNearPosition(*this, TEXT("Before the correction the old line still holds"),
	                 Timeline.Evaluate(1.5).Position, FVector(150.0, 0.0, 0.0), Tolerance);
	TestNearPosition(*this, TEXT("Towards the correction the unit goes to the corrected spot"),
	                 Timeline.Evaluate(2.25).Position, FVector(225.0, 40.0, 0.0), Tolerance);
	TestTrue(TEXT("After the correction the prediction has ended"), Timeline.Evaluate(4.0).bIsPastLast);

	// A correction at exactly a keyframe's time replaces that keyframe.
	Timeline.CorrectFrom(MakeKeyframe(2.5, FVector(250.0, -80.0, 0.0), 25.f));
	TestEqual(TEXT("A correction on a keyframe's time replaces it"), Timeline.GetNumKeyframes(), 3);
	TestNearPosition(*this, TEXT("The replacing keyframe counts"), Timeline.Evaluate(2.5).Position,
	                 FVector(250.0, -80.0, 0.0), Tolerance);

	// Older than everything held: only the correction is left.
	Timeline.CorrectFrom(MakeKeyframe(0.5, FVector(-10.0, 0.0, 0.0), 0.f));
	TestEqual(TEXT("A correction older than every keyframe leaves only itself"), Timeline.GetNumKeyframes(), 1);
	TestNearPosition(*this, TEXT("The unit is held at the correction"), Timeline.Evaluate(3.0).Position,
	                 FVector(-10.0, 0.0, 0.0), Tolerance);

	// A correction that is not finite changes nothing.
	FRTSMoveTimeline Untouched = MakeLineTimeline(3);
	const float NotANumber = std::numeric_limits<float>::quiet_NaN();
	const ERTSKeyframeAddResult Refused = Untouched.CorrectFrom(MakeKeyframe(1.5, FVector::ZeroVector, NotANumber));
	TestTrue(TEXT("A correction that is not finite is refused"), Refused == ERTSKeyframeAddResult::RejectedInvalid);
	TestEqual(TEXT("A refused correction drops nothing"), Untouched.GetNumKeyframes(), 3);

	// A whole prediction: corrects from its first keyframe and appends the others.
	FRTSMovePrediction Prediction;
	Prediction.AddKeyframe(MakeKeyframe(2.0, FVector(200.0, 0.0, 0.0), 20.f));
	Prediction.AddKeyframe(MakeKeyframe(6.0, FVector(200.0, 400.0, 0.0), 20.f));
	TestTrue(TEXT("A prediction is taken over"),
	         Untouched.ApplyPrediction(Prediction, 2.0) == ERTSPredictionApplyResult::Applied);
	TestEqual(TEXT("The prediction replaced the keyframes from its start"), Untouched.GetNumKeyframes(), 3);
	TestNearPosition(*this, TEXT("The prediction is followed"), Untouched.Evaluate(4.0).Position,
	                 FVector(200.0, 200.0, 0.0), Tolerance);
	TestTrue(TEXT("An empty prediction is refused"),
	         Untouched.ApplyPrediction(FRTSMovePrediction(), 2.0) == ERTSPredictionApplyResult::RejectedInvalid);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSMoveTimelineRingWrapTest, "RTS.Net.Keyframes.MoveTimeline.RingWrap",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSMoveTimelineRingWrapTest::RunTest(const FString& Parameters)
{
	using namespace RTSKeyframeTestHelpers;
	using namespace RTSMoveTimelineTestsPrivate;
	constexpr int32 NumAdds = 50;
	FRTSMoveTimeline Timeline;
	for (int32 Second = 1; Second <= NumAdds; ++Second)
	{
		const ERTSKeyframeAddResult Result = Timeline.AddKeyframe(MakeLineKeyframe(Second));
		const ERTSKeyframeAddResult Expected = Second <= FRTSMoveTimeline::Capacity
			                                       ? ERTSKeyframeAddResult::Added
			                                       : ERTSKeyframeAddResult::AddedDroppedOldest;
		if (Result != Expected)
		{
			AddError(FString::Printf(TEXT("Add %d did not report the ring state"), Second));
		}
	}
	const int32 OldestSecond = NumAdds - FRTSMoveTimeline::Capacity + 1;
	TestEqual(TEXT("A full ring holds its capacity"), Timeline.GetNumKeyframes(), FRTSMoveTimeline::Capacity);
	TestNear(*this, TEXT("The oldest keyframe is the one capacity adds back"), Timeline.GetFirstTime(),
	         static_cast<double>(OldestSecond), Tolerance);
	TestNear(*this, TEXT("The newest keyframe is the last add"), Timeline.GetLastTime(),
	         static_cast<double>(NumAdds), Tolerance);
	for (int32 Index = 0; Index < Timeline.GetNumKeyframes(); ++Index)
	{
		TestNear(*this, TEXT("Keyframes stay in time order across the wrap"),
		         Timeline.GetKeyframe(Index).TimeSeconds, static_cast<double>(OldestSecond + Index), Tolerance);
	}
	// Every segment of the wrapped ring still interpolates.
	for (int32 Second = OldestSecond; Second < NumAdds; ++Second)
	{
		TestNearPosition(*this, TEXT("A segment of a wrapped ring interpolates"),
		                 Timeline.Evaluate(Second + 0.5).Position, FVector(100.0 * Second + 50.0, 0.0, 0.0),
		                 Tolerance);
	}
	TestTrue(TEXT("Dropped keyframes are gone: earlier is before the first"),
	         Timeline.Evaluate(OldestSecond - 1.0).bIsBeforeFirst);

	// A correction in a wrapped ring, then adds that wrap again.
	Timeline.CorrectFrom(MakeLineKeyframe(NumAdds - 3));
	TestEqual(TEXT("A correction in a wrapped ring drops the later keyframes"), Timeline.GetNumKeyframes(),
	          FRTSMoveTimeline::Capacity - 3);
	for (int32 Second = NumAdds; Second <= NumAdds + FRTSMoveTimeline::Capacity; ++Second)
	{
		Timeline.AddKeyframe(MakeLineKeyframe(Second));
	}
	TestEqual(TEXT("The ring is full again"), Timeline.GetNumKeyframes(), FRTSMoveTimeline::Capacity);
	TestNear(*this, TEXT("The newest keyframe is the last add after the correction"), Timeline.GetLastTime(),
	         static_cast<double>(NumAdds + FRTSMoveTimeline::Capacity), Tolerance);
	Timeline.Reset();
	TestTrue(TEXT("Reset empties the timeline"), Timeline.GetIsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSMoveTimelinePruneTest, "RTS.Net.Keyframes.MoveTimeline.Prune",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSMoveTimelinePruneTest::RunTest(const FString& Parameters)
{
	using namespace RTSKeyframeTestHelpers;
	using namespace RTSMoveTimelineTestsPrivate;
	FRTSMoveTimeline Timeline = MakeLineTimeline(6);
	constexpr double Margin = 0.5;

	// At 4.2 s with a margin of 0.5 s the moment 3.7 s must stay drawable: it needs the keyframe at 3 s.
	TestEqual(TEXT("Prune drops the keyframes before the segment still needed"),
	          Timeline.PruneOlderThan(4.2, Margin), 2);
	TestNear(*this, TEXT("The start of the needed segment stays"), Timeline.GetFirstTime(), 3.0, Tolerance);
	TestNearPosition(*this, TEXT("The moment at the margin still interpolates"), Timeline.Evaluate(3.7).Position,
	                 FVector(370.0, 0.0, 0.0), Tolerance);
	TestEqual(TEXT("Pruning again at the same moment drops nothing"), Timeline.PruneOlderThan(4.2, Margin), 0);
	TestEqual(TEXT("Pruning before the first keyframe drops nothing"), Timeline.PruneOlderThan(1.0, Margin), 0);

	// Far past the end the newest keyframe stays: it is the value that is held.
	TestEqual(TEXT("Pruning far past the end keeps one keyframe"), Timeline.PruneOlderThan(100.0, Margin), 3);
	TestEqual(TEXT("One keyframe is left"), Timeline.GetNumKeyframes(), 1);
	TestNearPosition(*this, TEXT("The last value is still held"), Timeline.Evaluate(100.0).Position,
	                 FVector(600.0, 0.0, 0.0), Tolerance);
	TestEqual(TEXT("A negative margin counts as none"), Timeline.PruneOlderThan(100.0, -5.0), 0);

	FRTSMoveTimeline Empty;
	TestEqual(TEXT("Pruning an empty timeline drops nothing"), Empty.PruneOlderThan(10.0, Margin), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSMoveTimelineRefusedAddsTest, "RTS.Net.Keyframes.MoveTimeline.RefusedAdds",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSMoveTimelineRefusedAddsTest::RunTest(const FString& Parameters)
{
	using namespace RTSKeyframeTestHelpers;
	using namespace RTSMoveTimelineTestsPrivate;
	FRTSMoveTimeline Timeline = MakeLineTimeline(3);

	TestTrue(TEXT("A keyframe older than the newest is refused and reported"),
	         Timeline.AddKeyframe(MakeLineKeyframe(2)) == ERTSKeyframeAddResult::RejectedOutOfOrder);
	TestEqual(TEXT("A refused keyframe is not stored"), Timeline.GetNumKeyframes(), 3);
	const double NotANumber = std::numeric_limits<double>::quiet_NaN();
	const double Infinite = std::numeric_limits<double>::infinity();
	TestTrue(TEXT("A time that is not a number is refused"),
	         Timeline.AddKeyframe(MakeKeyframe(NotANumber, FVector::ZeroVector, 0.f))
	         == ERTSKeyframeAddResult::RejectedInvalid);
	TestTrue(TEXT("An infinite time is refused"),
	         Timeline.AddKeyframe(MakeKeyframe(Infinite, FVector::ZeroVector, 0.f))
	         == ERTSKeyframeAddResult::RejectedInvalid);
	TestTrue(TEXT("A position that is not a number is refused"),
	         Timeline.AddKeyframe(MakeKeyframe(9.0, FVector(0.0, NotANumber, 0.0), 0.f))
	         == ERTSKeyframeAddResult::RejectedInvalid);
	TestEqual(TEXT("Refused keyframes leave the timeline alone"), Timeline.GetNumKeyframes(), 3);

	// The same time twice: a jump at that moment. The later keyframe counts from that moment on.
	TestTrue(TEXT("A keyframe with the newest time is stored"),
	         GetWasStored(Timeline.AddKeyframe(MakeKeyframe(3.0, FVector(300.0, 500.0, 0.0), 30.f))));
	TestEqual(TEXT("Both keyframes of a jump are held"), Timeline.GetNumKeyframes(), 4);
	TestNearPosition(*this, TEXT("Just before the jump the old line"), Timeline.Evaluate(2.999).Position,
	                 FVector(299.9, 0.0, 0.0), Tolerance);
	TestNearPosition(*this, TEXT("On the jump the later keyframe"), Timeline.Evaluate(3.0).Position,
	                 FVector(300.0, 500.0, 0.0), Tolerance);
	Timeline.AddKeyframe(MakeKeyframe(4.0, FVector(400.0, 500.0, 0.0), 30.f));
	TestNearPosition(*this, TEXT("After the jump the line goes on from the later keyframe"),
	                 Timeline.Evaluate(3.5).Position, FVector(350.0, 500.0, 0.0), Tolerance);

	// A segment without length in space: the unit stands still, with a velocity of zero.
	Timeline.AddKeyframe(MakeKeyframe(6.0, FVector(400.0, 500.0, 0.0), 30.f));
	const FRTSMoveSample Standing = Timeline.Evaluate(5.0);
	TestNearPosition(*this, TEXT("A segment without length holds the position"), Standing.Position,
	                 FVector(400.0, 500.0, 0.0), Tolerance);
	TestNearPosition(*this, TEXT("A segment without length has no velocity"), Standing.Velocity,
	                 FVector::ZeroVector, Tolerance);

	// Three keyframes on one moment.
	FRTSMoveTimeline Stacked;
	for (int32 Index = 0; Index < 3; ++Index)
	{
		Stacked.AddKeyframe(MakeKeyframe(1.0, FVector(100.0 * Index, 0.0, 0.0), 0.f));
	}
	const FRTSMoveSample OnStack = Stacked.Evaluate(1.0);
	TestTrue(TEXT("Keyframes on one moment give a finite sample"),
	         OnStack.bIsValid && not OnStack.Position.ContainsNaN() && not OnStack.Velocity.ContainsNaN());
	TestNearPosition(*this, TEXT("Of keyframes on one moment the last one counts"), OnStack.Position,
	                 FVector(200.0, 0.0, 0.0), Tolerance);
	return true;
}

#endif
