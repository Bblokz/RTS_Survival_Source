// Copyright (C) Bas Blokzijl - All rights reserved.

// QA for FRTSMoveTimeline::ApplyPrediction where a correction arrives late, the clock was reset under the
// timeline, or the host started a new epoch for the unit.
#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "RTS_Survival/Game/Net/Keyframes/RTSMoveTimeline.h"
#include "RTS_Survival/Game/Net/Keyframes/Tests/RTSKeyframeTestHelpers.h"

namespace RTSMoveTimelineBlendTestsPrivate
{
	constexpr double Tolerance = 0.001;
	constexpr int32 FramesPerSecond = 60;
	constexpr double SpeedCmPerSecond = 700.0;
	constexpr double CorrectionTime = 1.0;
	constexpr double InterpolationDelaySeconds = 0.1;
	constexpr int32 NumFramesWatched = 30;

	FRTSMovePrediction MakePrediction(const uint8 Epoch, const uint16 Sequence, const FRTSMoveKeyframe& First)
	{
		FRTSMovePrediction Prediction;
		Prediction.Epoch = Epoch;
		Prediction.Sequence = Sequence;
		Prediction.AddKeyframe(First);
		return Prediction;
	}

	/** What a viewer sees of one late correction. */
	struct FLateCorrectionResult
	{
		// How far the drawn unit moved in the frame the correction arrived, without time passing.
		double JumpOnArrivalCm = 0.0;
		// The most the drawn unit moved in one frame beyond what a unit at the test speed moves in it.
		double WorstExtraStepCm = 0.0;
		double WorstYawStepDegrees = 0.0;
		// Distance to the correction's own curve at the end of the blend time.
		double OffCurveAfterBlendCm = 0.0;
	};

	/**
	 * A unit driven straight along X at 7 m/s that in truth took a corner: the correction from 1.0 s puts it 60 cm
	 * away, facing 90 degrees on, driving along Y. It reaches a client that draws 0.1 s behind, LatenessSeconds
	 * later than a correction that arrives in time.
	 */
	FLateCorrectionResult RunLateCorrection(const double LatenessSeconds)
	{
		using namespace RTSKeyframeTestHelpers;
		const FVector CorrectedPosition(660.0, 45.0, 0.0);
		FRTSMoveTimeline Timeline;
		Timeline.AddKeyframe(MakeKeyframe(0.0, FVector::ZeroVector, 0.f));
		Timeline.AddKeyframe(MakeKeyframe(4.0, FVector(SpeedCmPerSecond * 4.0, 0.0, 0.0), 0.f));
		FRTSMovePrediction Correction = MakePrediction(0, 1, MakeKeyframe(CorrectionTime, CorrectedPosition, 90.f));
		Correction.AddKeyframe(MakeKeyframe(CorrectionTime + 4.0,
		                                    CorrectedPosition + FVector(0.0, SpeedCmPerSecond * 4.0, 0.0), 90.f));

		const double RenderTime = CorrectionTime - InterpolationDelaySeconds + LatenessSeconds;
		const FRTSMoveSample Before = Timeline.Evaluate(RenderTime);
		Timeline.ApplyPrediction(Correction, RenderTime);
		FRTSMoveSample Previous = Timeline.Evaluate(RenderTime);
		FLateCorrectionResult Result;
		Result.JumpOnArrivalCm = FVector::Dist(Previous.Position, Before.Position);
		Result.WorstYawStepDegrees = FMath::Abs(FRotator3f::NormalizeAxis(Previous.YawDegrees - Before.YawDegrees));
		for (int32 Frame = 1; Frame <= NumFramesWatched; ++Frame)
		{
			const FRTSMoveSample Drawn = Timeline.Evaluate(RenderTime + static_cast<double>(Frame) / FramesPerSecond);
			const double ExtraStep = FVector::Dist(Drawn.Position, Previous.Position) - SpeedCmPerSecond / FramesPerSecond;
			const float YawStep = FMath::Abs(FRotator3f::NormalizeAxis(Drawn.YawDegrees - Previous.YawDegrees));
			Result.WorstExtraStepCm = FMath::Max(Result.WorstExtraStepCm, ExtraStep);
			Result.WorstYawStepDegrees = FMath::Max(Result.WorstYawStepDegrees, static_cast<double>(YawStep));
			Previous = Drawn;
		}
		const double BlendEnd = FMath::Max(RenderTime + FRTSMoveTimeline::DefaultMinBlendSeconds, CorrectionTime);
		const FVector OnCorrection = CorrectedPosition + FVector(0.0, SpeedCmPerSecond * (BlendEnd - CorrectionTime), 0.0);
		Result.OffCurveAfterBlendCm = FVector::Dist(Timeline.Evaluate(BlendEnd).Position, OnCorrection);
		return Result;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSMoveTimelineLateCorrectionTest,
                                 "RTS.Net.Keyframes.MoveTimeline.LateCorrectionBlends",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSMoveTimelineLateCorrectionTest::RunTest(const FString& Parameters)
{
	using namespace RTSKeyframeTestHelpers;
	using namespace RTSMoveTimelineBlendTestsPrivate;
	// Lateness, and the most the unit may move in one frame beyond its own driving: 1.5 times what the blend
	// measures (0, 0, 3.0, 5.7, 8.6 and 24.2 cm). A jump to the correction measures 7.7 cm at 60 ms late,
	// 31.6 at 80 ms, 60.2 at 100 ms and 159.1 at 200 ms.
	constexpr int32 NumCases = 6;
	constexpr double LatenessSeconds[NumCases] = {0.0, 0.03, 0.06, 0.08, 0.1, 0.2};
	constexpr double MaxExtraStepCm[NumCases] = {1.0, 1.0, 4.5, 8.6, 12.9, 36.3};
	// The 90 degrees are turned over the blend time: 15 degrees per frame. A jump turns up to all 90 in one.
	constexpr double MaxYawStepDegrees = 16.0;
	for (int32 Case = 0; Case < NumCases; ++Case)
	{
		const FLateCorrectionResult Result = RunLateCorrection(LatenessSeconds[Case]);
		const int32 LatenessMs = FMath::RoundToInt32(LatenessSeconds[Case] * 1000.0);
		UE_LOG(LogTemp, Display,
		       TEXT("RTS_NET_KEYFRAME_LATE_CORRECTION late_ms=%d jump_on_arrival_cm=%.3f worst_extra_step_cm=%.2f worst_yaw_step_deg=%.2f off_curve_after_blend_cm=%.3f"),
		       LatenessMs, Result.JumpOnArrivalCm, Result.WorstExtraStepCm, Result.WorstYawStepDegrees,
		       Result.OffCurveAfterBlendCm);
		TestAtMost(*this, *FString::Printf(TEXT("%d ms late: the unit does not move in the frame of arrival"), LatenessMs),
		           Result.JumpOnArrivalCm, Tolerance);
		TestAtMost(*this, *FString::Printf(TEXT("%d ms late: no frame moves the unit far beyond its driving"), LatenessMs),
		           Result.WorstExtraStepCm, MaxExtraStepCm[Case]);
		TestAtMost(*this, *FString::Printf(TEXT("%d ms late: the unit turns over the blend time"), LatenessMs),
		           Result.WorstYawStepDegrees, MaxYawStepDegrees);
		TestAtMost(*this, *FString::Printf(TEXT("%d ms late: after the blend time the unit is on the correction"), LatenessMs),
		           Result.OffCurveAfterBlendCm, Tolerance);
	}

	// A late prediction that agrees with what is drawn (the next stretch of a known path) is taken as it is: a
	// blend would cut the corner both curves have.
	FRTSMoveTimeline Agreeing;
	Agreeing.AddKeyframe(MakeKeyframe(0.0, FVector::ZeroVector, 0.f));
	Agreeing.AddKeyframe(MakeKeyframe(1.0, FVector(700.0, 0.0, 0.0), 0.f));
	Agreeing.AddKeyframe(MakeKeyframe(2.0, FVector(700.0, 700.0, 0.0), 0.f));
	FRTSMovePrediction Extension = MakePrediction(0, 1, MakeKeyframe(0.98, FVector(686.0, 0.0, 0.0), 0.f));
	Extension.AddKeyframe(MakeKeyframe(1.0, FVector(700.0, 0.0, 0.0), 0.f));
	Extension.AddKeyframe(MakeKeyframe(3.0, FVector(700.0, 1400.0, 0.0), 0.f));
	Agreeing.ApplyPrediction(Extension, 0.95);
	TestNearPosition(*this, TEXT("A late prediction that agrees with the drawn path keeps its corner"),
	                 Agreeing.Evaluate(1.0).Position, FVector(700.0, 0.0, 0.0), Tolerance);

	// With the blend switched off a late correction is jumped to, as the host's copy does.
	FRTSMoveTimeline Jumping;
	Jumping.AddKeyframe(MakeKeyframe(0.0, FVector::ZeroVector, 0.f));
	Jumping.AddKeyframe(MakeKeyframe(4.0, FVector(400.0, 0.0, 0.0), 0.f));
	Jumping.ApplyPrediction(MakePrediction(0, 1, MakeKeyframe(1.0, FVector(100.0, 50.0, 0.0), 0.f)), 1.5, 0.0);
	TestNearPosition(*this, TEXT("Without a blend time the drawn unit is on the correction at once"),
	                 Jumping.Evaluate(1.5).Position, FVector(100.0, 50.0, 0.0), Tolerance);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSMoveTimelineClockResetTest,
                                 "RTS.Net.Keyframes.MoveTimeline.RenderTimeFollowsClockReset",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSMoveTimelineClockResetTest::RunTest(const FString& Parameters)
{
	using namespace RTSKeyframeTestHelpers;
	using namespace RTSMoveTimelineBlendTestsPrivate;
	// The client drew this unit at host time 101 s. Then its clock was reset to a new time base and the timeline
	// was not: the render time it is told from now on lies far before the one it knew.
	FRTSMoveTimeline Timeline;
	Timeline.AddKeyframe(MakeKeyframe(100.0, FVector::ZeroVector, 0.f));
	Timeline.AddKeyframe(MakeKeyframe(104.0, FVector(400.0, 0.0, 0.0), 0.f));
	Timeline.PruneOlderThan(101.0, 1.0);

	FRTSMovePrediction OnNewBase = MakePrediction(0, 1, MakeKeyframe(5.2, FVector::ZeroVector, 0.f));
	OnNewBase.AddKeyframe(MakeKeyframe(9.2, FVector(400.0, 0.0, 0.0), 0.f));
	Timeline.ApplyPrediction(OnNewBase, 5.0);
	TestEqual(TEXT("The prediction on the new time base replaced the old keyframes"), Timeline.GetNumKeyframes(), 2);

	// A correction for 5.5 s arrives while 5.3 s is drawn. The timeline must take 5.3 s for the drawn moment, not
	// the 101 s of before the reset: otherwise it sees nothing to keep and the unit jumps.
	constexpr double RenderTime = 5.3;
	const FVector DrawnBefore = Timeline.Evaluate(RenderTime).Position;
	FRTSMovePrediction Correction = MakePrediction(0, 2, MakeKeyframe(5.5, FVector(30.0, 40.0, 0.0), 0.f));
	Correction.AddKeyframe(MakeKeyframe(9.5, FVector(430.0, 40.0, 0.0), 0.f));
	Timeline.ApplyPrediction(Correction, RenderTime);
	TestNearPosition(*this, TEXT("After a clock reset a correction still leaves the drawn unit where it is"),
	                 Timeline.Evaluate(RenderTime).Position, DrawnBefore, Tolerance);
	TestNearPosition(*this, TEXT("After a clock reset the unit bends towards the correction from the drawn moment"),
	                 Timeline.Evaluate(5.4).Position, FVector(20.0, 20.0, 0.0), Tolerance);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSMoveTimelineEpochTest, "RTS.Net.Keyframes.MoveTimeline.NewerEpochStartsAfresh",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSMoveTimelineEpochTest::RunTest(const FString& Parameters)
{
	using namespace RTSKeyframeTestHelpers;
	using namespace RTSMoveTimelineBlendTestsPrivate;
	constexpr double RenderTime = 0.5;
	constexpr int32 NumCases = 2;
	// The host made its record for this unit anew, so its numbers start at 0 again, while the client still holds
	// the timeline of the stay before. 0 is not newer than 500, and it is "newer" than 40000 only by the wrap.
	constexpr uint16 LastSequenceHeld[NumCases] = {500, 40000};
	const FVector NewPlace(900.0, 50.0, 0.0);
	for (int32 Case = 0; Case < NumCases; ++Case)
	{
		FRTSMoveTimeline Timeline;
		FRTSMovePrediction Held = MakePrediction(0, LastSequenceHeld[Case], MakeKeyframe(0.0, FVector::ZeroVector, 0.f));
		Held.AddKeyframe(MakeKeyframe(4.0, FVector(400.0, 0.0, 0.0), 0.f));
		Timeline.ApplyPrediction(Held, 0.0);
		const ERTSPredictionApplyResult Result = Timeline.ApplyPrediction(
			MakePrediction(1, 0, MakeKeyframe(1.0, NewPlace, 0.f)), RenderTime);
		TestTrue(*FString::Printf(TEXT("After number %d the first prediction of a newer epoch is taken over"),
		                          LastSequenceHeld[Case]), Result == ERTSPredictionApplyResult::Applied);
		TestEqual(TEXT("A newer epoch leaves only its own keyframes"), Timeline.GetNumKeyframes(), 1);
		TestNearPosition(*this, TEXT("Nothing is interpolated from the stay before"), Timeline.Evaluate(RenderTime).Position,
		                 NewPlace, Tolerance);
		TestEqual(TEXT("The timeline reports the epoch it holds"), static_cast<int32>(Timeline.GetLastEpoch()), 1);

		// A prediction of the old stay that was still under way: ignored, whatever its number and flag say.
		FRTSMovePrediction LateOldStay = MakePrediction(0, static_cast<uint16>(LastSequenceHeld[Case] + 1),
		                                                MakeKeyframe(0.9, FVector(90.0, 0.0, 0.0), 0.f));
		LateOldStay.bIsTeleport = true;
		TestTrue(TEXT("A late prediction of an older epoch is ignored, also with the teleport flag"),
		         Timeline.ApplyPrediction(LateOldStay, RenderTime) == ERTSPredictionApplyResult::IgnoredStale);
		TestNearPosition(*this, TEXT("An ignored old epoch does not move the unit"), Timeline.Evaluate(2.0).Position,
		                 NewPlace, Tolerance);
		TestTrue(TEXT("Within the new epoch the sequence numbers count as before"),
		         Timeline.ApplyPrediction(MakePrediction(1, 1, MakeKeyframe(1.2, NewPlace, 0.f)), RenderTime)
		         == ERTSPredictionApplyResult::Applied);
		TestTrue(TEXT("Within the new epoch an older number is ignored"),
		         Timeline.ApplyPrediction(MakePrediction(1, 0, MakeKeyframe(1.3, NewPlace, 0.f)), RenderTime)
		         == ERTSPredictionApplyResult::IgnoredStale);
	}

	// A late teleport of the same epoch is ignored like any other late prediction.
	FRTSMoveTimeline SameEpoch;
	SameEpoch.ApplyPrediction(MakePrediction(3, 8, MakeKeyframe(1.0, NewPlace, 0.f)), RenderTime);
	FRTSMovePrediction LateTeleport = MakePrediction(3, 7, MakeKeyframe(0.9, FVector::ZeroVector, 0.f));
	LateTeleport.bIsTeleport = true;
	TestTrue(TEXT("A late teleport does not wipe a newer prediction"),
	         SameEpoch.ApplyPrediction(LateTeleport, RenderTime) == ERTSPredictionApplyResult::IgnoredStale);
	TestEqual(TEXT("The newer prediction is still held"), SameEpoch.GetNumKeyframes(), 1);

	TestTrue(TEXT("Epoch 0 comes after epoch 255"), FRTSMoveTimeline::GetIsEpochNewer(0, 255));
	TestFalse(TEXT("Epoch 255 does not come after epoch 0"), FRTSMoveTimeline::GetIsEpochNewer(255, 0));
	TestFalse(TEXT("An epoch is not newer than itself"), FRTSMoveTimeline::GetIsEpochNewer(9, 9));
	return true;
}

#endif
