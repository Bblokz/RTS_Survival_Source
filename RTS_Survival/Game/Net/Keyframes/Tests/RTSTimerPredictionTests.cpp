// Copyright (C) Bas Blokzijl - All rights reserved.

// QA for FRTSTimerPrediction and TRTSStepTimeline: progress from start and end time, corrections, pause, steps.
#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "RTS_Survival/Game/Net/Keyframes/RTSStepTimeline.h"
#include "RTS_Survival/Game/Net/Keyframes/RTSTimerPrediction.h"
#include "RTS_Survival/Game/Net/Keyframes/Tests/RTSKeyframeTestHelpers.h"

namespace RTSTimerPredictionTestsPrivate
{
	constexpr double Tolerance = 0.0001;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSTimerPredictionProgressTest, "RTS.Net.Keyframes.Timer.Progress",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSTimerPredictionProgressTest::RunTest(const FString& Parameters)
{
	using namespace RTSKeyframeTestHelpers;
	using namespace RTSTimerPredictionTestsPrivate;
	// Training that takes 20 s, started at 100 s.
	const FRTSTimerPrediction Timer = FRTSTimerPrediction::MakeRunning(100.0, 120.0);
	TestNear(*this, TEXT("Before the start there is no progress"), Timer.GetProgressAt(90.0), 0.0, Tolerance);
	TestNear(*this, TEXT("At the start there is no progress"), Timer.GetProgressAt(100.0), 0.0, Tolerance);
	TestNear(*this, TEXT("A quarter of the time is a quarter of the progress"), Timer.GetProgressAt(105.0), 0.25,
	         Tolerance);
	TestNear(*this, TEXT("At the end the progress is full"), Timer.GetProgressAt(120.0), 1.0, Tolerance);
	TestNear(*this, TEXT("After the end the progress stays full"), Timer.GetProgressAt(500.0), 1.0, Tolerance);
	TestFalse(TEXT("Not finished before the end"), Timer.GetIsFinishedAt(119.9));
	TestTrue(TEXT("Finished at the end"), Timer.GetIsFinishedAt(120.0));
	TestNear(*this, TEXT("Time left counts down"), Timer.GetRemainingSecondsAt(105.0), 15.0, Tolerance);
	TestNear(*this, TEXT("Time left is never negative"), Timer.GetRemainingSecondsAt(130.0), 0.0, Tolerance);
	TestNear(*this, TEXT("Before the start the whole duration is left"), Timer.GetRemainingSecondsAt(90.0), 20.0,
	         Tolerance);

	// Taken over halfway: 40 % done at 200 s, done at 230 s.
	const FRTSTimerPrediction Partial = FRTSTimerPrediction::MakeRunning(200.0, 230.0, 0.4f);
	TestNear(*this, TEXT("Progress starts at the start value"), Partial.GetProgressAt(200.0), 0.4, Tolerance);
	TestNear(*this, TEXT("Progress runs from the start value to full"), Partial.GetProgressAt(215.0), 0.7,
	         Tolerance);

	const FRTSTimerPrediction Instant = FRTSTimerPrediction::MakeRunning(50.0, 50.0);
	TestNear(*this, TEXT("A step without duration is done at its start"), Instant.GetProgressAt(50.0), 1.0,
	         Tolerance);
	TestNear(*this, TEXT("A step without duration has not begun before its start"), Instant.GetProgressAt(49.0),
	         0.0, Tolerance);
	const FRTSTimerPrediction Backwards = FRTSTimerPrediction::MakeRunning(50.0, 40.0, 0.5f);
	TestNear(*this, TEXT("An end before the start counts as done"), Backwards.GetProgressAt(60.0), 1.0, Tolerance);
	const FRTSTimerPrediction Clamped = FRTSTimerPrediction::MakeRunning(0.0, 10.0, 7.f);
	TestNear(*this, TEXT("A start value above 1 is clamped"), Clamped.GetProgressAt(0.0), 1.0, Tolerance);

	const FRTSTimerPrediction Unset = FRTSTimerPrediction();
	TestTrue(TEXT("A timer nobody set is paused"), Unset.GetIsPaused());
	TestNear(*this, TEXT("A timer nobody set has no progress"), Unset.GetProgressAt(1000.0), 0.0, Tolerance);
	TestFalse(TEXT("A timer nobody set never finishes"), Unset.GetIsFinishedAt(1000.0));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSTimerPredictionCorrectionTest, "RTS.Net.Keyframes.Timer.CorrectionAndPause",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSTimerPredictionCorrectionTest::RunTest(const FString& Parameters)
{
	using namespace RTSKeyframeTestHelpers;
	using namespace RTSTimerPredictionTestsPrivate;
	// Construction of 40 s from 0 s. At 10 s a second builder joins: the remaining 30 s take 15 s.
	FRTSTimerPrediction Timer = FRTSTimerPrediction::MakeRunning(0.0, 40.0);
	Timer.CorrectEndTime(10.0, 25.0);
	TestNear(*this, TEXT("A rate change keeps the progress at that moment"), Timer.GetProgressAt(10.0), 0.25,
	         Tolerance);
	TestNear(*this, TEXT("After a rate change the progress runs at the new rate"), Timer.GetProgressAt(17.5),
	         0.625, Tolerance);
	TestNear(*this, TEXT("After a rate change the step ends at the new end"), Timer.GetProgressAt(25.0), 1.0,
	         Tolerance);
	TestNear(*this, TEXT("The corrected timer starts at the moment of the change"), Timer.GetStartTime(), 10.0,
	         Tolerance);

	// Paused at 15 s with half done and 10 s left, resumed at 100 s.
	Timer.Pause(15.0);
	TestTrue(TEXT("A paused timer says so"), Timer.GetIsPaused());
	TestNear(*this, TEXT("Pausing keeps the progress of that moment"), Timer.GetProgressAt(15.0), 0.5, Tolerance);
	TestNear(*this, TEXT("A paused timer stands still"), Timer.GetProgressAt(99.0), 0.5, Tolerance);
	TestFalse(TEXT("A paused timer does not finish"), Timer.GetIsFinishedAt(99.0));
	TestNear(*this, TEXT("A paused timer remembers the time left"), Timer.GetRemainingSecondsAt(99.0), 10.0,
	         Tolerance);
	Timer.Pause(50.0);
	TestNear(*this, TEXT("Pausing twice changes nothing"), Timer.GetStartTime(), 15.0, Tolerance);

	Timer.Resume(100.0);
	TestFalse(TEXT("A resumed timer runs"), Timer.GetIsPaused());
	TestNear(*this, TEXT("Resuming goes on from the frozen progress"), Timer.GetProgressAt(100.0), 0.5, Tolerance);
	TestNear(*this, TEXT("Resuming runs at the rate it had"), Timer.GetProgressAt(105.0), 0.75, Tolerance);
	TestNear(*this, TEXT("Resuming ends after the time that was left"), Timer.GetEndTime(), 110.0, Tolerance);
	TestTrue(TEXT("A resumed timer finishes"), Timer.GetIsFinishedAt(110.0));
	Timer.Resume(105.0);
	TestNear(*this, TEXT("Resuming a running timer changes nothing"), Timer.GetEndTime(), 110.0, Tolerance);

	// What a client does with a correction: it replaces the timer it held.
	FRTSTimerPrediction ClientTimer = FRTSTimerPrediction::MakeRunning(0.0, 40.0);
	ClientTimer = FRTSTimerPrediction::MakePaused(20.0, 0.5f, 20.0);
	TestNear(*this, TEXT("A received pause freezes the progress"), ClientTimer.GetProgressAt(35.0), 0.5, Tolerance);
	TestNear(*this, TEXT("A received pause carries the time left"), ClientTimer.GetRemainingSecondsAt(35.0), 20.0,
	         Tolerance);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSTimerPredictionCorrectPausedTest,
                                 "RTS.Net.Keyframes.Timer.CorrectEndTimeWhilePaused",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSTimerPredictionCorrectPausedTest::RunTest(const FString& Parameters)
{
	using namespace RTSKeyframeTestHelpers;
	using namespace RTSTimerPredictionTestsPrivate;
	// A build paused at 40 % with 12 s to go. While it is paused its rate changes: 30 s to go.
	FRTSTimerPrediction Timer = FRTSTimerPrediction::MakePaused(100.0, 0.4f, 12.0);
	Timer.CorrectEndTime(105.0, 135.0);
	TestTrue(TEXT("A paused timer stays paused when its end is corrected"), Timer.GetIsPaused());
	TestNear(*this, TEXT("A paused timer keeps its progress when its end is corrected"), Timer.GetProgressAt(105.0),
	         0.4, Tolerance);
	TestNear(*this, TEXT("A paused timer does not run on after its end was corrected"), Timer.GetProgressAt(130.0),
	         0.4, Tolerance);
	TestFalse(TEXT("A paused timer never finishes"), Timer.GetIsFinishedAt(1000.0));
	TestNear(*this, TEXT("The correction changed the time left"), Timer.GetRemainingSecondsAt(120.0), 30.0,
	         Tolerance);

	Timer.Resume(200.0);
	TestFalse(TEXT("Resume makes it run"), Timer.GetIsPaused());
	TestNear(*this, TEXT("After resume it ends the corrected time later"), Timer.GetEndTime(), 230.0, Tolerance);
	TestNear(*this, TEXT("After resume it runs from the frozen progress"), Timer.GetProgressAt(215.0), 0.7,
	         Tolerance);

	// An end in the past for a paused timer: nothing left, still paused.
	FRTSTimerPrediction Done = FRTSTimerPrediction::MakePaused(100.0, 0.9f, 5.0);
	Done.CorrectEndTime(110.0, 90.0);
	TestTrue(TEXT("A paused timer with an end in the past stays paused"), Done.GetIsPaused());
	TestNear(*this, TEXT("A paused timer with an end in the past has nothing left"),
	         Done.GetRemainingSecondsAt(110.0), 0.0, Tolerance);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSStepTimelineTest, "RTS.Net.Keyframes.StepTimeline.Steps",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSStepTimelineTest::RunTest(const FString& Parameters)
{
	using namespace RTSKeyframeTestHelpers;
	constexpr int32 Untouched = -1;
	TRTSStepTimeline<int32> Ammo;
	int32 Value = Untouched;
	TestFalse(TEXT("An empty step timeline has no value"), Ammo.Evaluate(1.0, Value));
	TestEqual(TEXT("An empty step timeline leaves the output alone"), Value, Untouched);

	Ammo.AddStep(10.0, 5);
	Ammo.AddStep(12.0, 4);
	Ammo.AddStep(14.0, 3);
	TestTrue(TEXT("A step timeline with steps has a value"), Ammo.Evaluate(9.0, Value));
	TestEqual(TEXT("Before the first step the first value"), Value, 5);
	Ammo.Evaluate(11.999, Value);
	TestEqual(TEXT("A value holds until the next step"), Value, 5);
	Ammo.Evaluate(12.0, Value);
	TestEqual(TEXT("A value changes on its step, without interpolation"), Value, 4);
	Ammo.Evaluate(99.0, Value);
	TestEqual(TEXT("After the last step the last value"), Value, 3);

	TestTrue(TEXT("A step older than the newest is refused"),
	         Ammo.AddStep(13.0, 9) == ERTSKeyframeAddResult::RejectedOutOfOrder);
	Ammo.CorrectFrom(11.0, 7);
	TestEqual(TEXT("A correction drops the steps at or after its time"), Ammo.GetNumSteps(), 2);
	Ammo.Evaluate(13.0, Value);
	TestEqual(TEXT("After a correction its value holds"), Value, 7);

	// More steps than the timeline holds: the oldest go.
	for (int32 Step = 0; Step < 10; ++Step)
	{
		Ammo.AddStep(20.0 + Step, 100 + Step);
	}
	TestEqual(TEXT("A full step timeline holds its capacity"), Ammo.GetNumSteps(), 4);
	Ammo.Evaluate(27.5, Value);
	TestEqual(TEXT("A wrapped step timeline still reads the right step"), Value, 107);
	TestEqual(TEXT("Prune keeps the step in effect"), Ammo.PruneOlderThan(28.5, 0.0), 2);
	Ammo.Evaluate(28.5, Value);
	TestEqual(TEXT("The step in effect survives the prune"), Value, 108);

	TRTSStepTimeline<bool, 2> Flag;
	bool bFlag = false;
	Flag.AddStep(1.0, true);
	Flag.AddStep(2.0, false);
	Flag.Evaluate(1.5, bFlag);
	TestTrue(TEXT("A flag reads the step in effect"), bFlag);
	return true;
}

#endif
