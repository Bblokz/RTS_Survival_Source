// Copyright (C) Bas Blokzijl - All rights reserved.

// QA for what the host makes of a soldier before the send rule sees it (RTSNetHostSquads.h): which yaw a
// moving soldier is sent with (FRTSNetSoldierFacing) and where a soldier is taken to be between two ticks of
// its movement (FRTSNetSteppedMotion).
#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "RTS_Survival/Game/Net/State/RTSNetHostSquads.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetSoldierFacingTest, "RTS.Net.State.SoldierFacing",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetSoldierFacingTest::RunTest(const FString& Parameters)
{
	const FVector MarchingNorthEast(300.0, 300.0, 0.0);
	const FVector Creeping(30.0, 0.0, 0.0);
	const FVector Shuffling(140.0, 0.0, 0.0);
	TestEqual(TEXT("a standing soldier is sent as it faces"),
	          FRTSNetSoldierFacing::GetYawToSend(77.f, FVector::ZeroVector, 0.0), 77.f);
	TestEqual(TEXT("a creeping soldier too: it has no course"), FRTSNetSoldierFacing::GetYawToSend(77.f, Creeping, 0.0), 77.f);
	TestFalse(TEXT("and is never off course"), FRTSNetSoldierFacing::GetIsOffCourse(77.f, Creeping));
	TestEqual(TEXT("a soldier that shuffles at 140 cm/s has no course either"),
	          FRTSNetSoldierFacing::GetYawToSend(77.f, Shuffling, 0.0), 77.f);
	TestEqual(TEXT("at 160 cm/s it has one"),
	          FRTSNetSoldierFacing::GetYawToSend(3.f, FVector(160.0, 0.0, 0.0), 0.0), 0.f, 0.001f);
	TestEqual(TEXT("a marching soldier that faces its course is sent the course"),
	          FRTSNetSoldierFacing::GetYawToSend(48.f, MarchingNorthEast, 0.0), 45.f, 0.001f);
	TestFalse(TEXT("3 degrees off is on course"), FRTSNetSoldierFacing::GetIsOffCourse(48.f, MarchingNorthEast));
	TestTrue(TEXT("a soldier that set off the other way is off course"),
	         FRTSNetSoldierFacing::GetIsOffCourse(-135.f, MarchingNorthEast));
	TestTrue(TEXT("measured the short way round: 170 against -175 is 15 degrees"),
	         FRTSNetSoldierFacing::GetIsOffCourse(170.f, FVector(-300.0, -26.2, 0.0)));
	TestEqual(TEXT("while it turns it is sent the course it turns to"),
	          FRTSNetSoldierFacing::GetYawToSend(-135.f, MarchingNorthEast, 0.5), 45.f, 0.001f);
	TestEqual(TEXT("a soldier that moves backwards for longer than a turn takes is sent as it faces"),
	          FRTSNetSoldierFacing::GetYawToSend(-135.f, MarchingNorthEast, 0.9), -135.f);
	TestEqual(TEXT("falling does not make a course"),
	          FRTSNetSoldierFacing::GetYawToSend(77.f, FVector(0.0, 0.0, -900.0), 0.0), 77.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetSoldierFacingStateTest, "RTS.Net.State.SoldierFacing.Hysteresis",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetSoldierFacingStateTest::RunTest(const FString& Parameters)
{
	const FVector MarchingEast(300.0, 0.0, 0.0);
	FRTSNetSoldierFacing::FState State;
	// The soldier backs off: it faces west and moves east.
	TestEqual(TEXT("a turn that just began is sent as the course"),
	          FRTSNetSoldierFacing::Update(State, 180.f, MarchingEast, 10.0), 0.f, 0.001f);
	TestEqual(TEXT("still within the time a turn takes"),
	          FRTSNetSoldierFacing::Update(State, 180.f, MarchingEast, 10.7), 0.f, 0.001f);
	TestEqual(TEXT("off course for longer than a turn takes: sent as it faces"),
	          FRTSNetSoldierFacing::Update(State, 180.f, MarchingEast, 10.9), 180.f);
	// It sways across the 10 degree line for a moment: the time off course runs on, so it is still sent as it
	// faces, which is within the tolerance of its course now.
	TestEqual(TEXT("a moment on course is sent as it faces"),
	          FRTSNetSoldierFacing::Update(State, 5.f, MarchingEast, 11.0), 5.f, 0.001f);
	TestTrue(TEXT("and does not end the time off course"), State.bIsOffCourse);
	TestEqual(TEXT("off again after 0.1 s: sent as it faces at once, no new turn allowance"),
	          FRTSNetSoldierFacing::Update(State, 40.f, MarchingEast, 11.1), 40.f);
	// It faces its course for 0.3 s without a break: the next turn gets the allowance again.
	FRTSNetSoldierFacing::Update(State, 5.f, MarchingEast, 11.2);
	FRTSNetSoldierFacing::Update(State, 4.f, MarchingEast, 11.4);
	TestTrue(TEXT("0.2 s on course is not enough"), State.bIsOffCourse);
	FRTSNetSoldierFacing::Update(State, 3.f, MarchingEast, 11.5);
	TestFalse(TEXT("0.3 s on course ends the time off course"), State.bIsOffCourse);
	TestEqual(TEXT("so a new turn is sent as the course again"),
	          FRTSNetSoldierFacing::Update(State, 90.f, MarchingEast, 11.6), 0.f, 0.001f);
	// A soldier that stops starts anew.
	FRTSNetSoldierFacing::Update(State, 90.f, FVector(100.0, 0.0, 0.0), 11.7);
	TestFalse(TEXT("a soldier without a course is not off it"), State.bIsOffCourse);
	TestEqual(TEXT("and is sent as it faces"), FRTSNetSoldierFacing::Update(State, 90.f, FVector(100.0, 0.0, 0.0), 11.8), 90.f);

	// A start from a stand, as run s4_slice3f logged it: the soldier faces east, is ordered west, and turns
	// while it runs up to its speed. Every read from the first moving one is sent as the course: one yaw.
	FRTSNetSoldierFacing::FState Start;
	TestEqual(TEXT("standing: as it faces"), FRTSNetSoldierFacing::Update(Start, 0.f, FVector::ZeroVector, 20.0), 0.f);
	TestEqual(TEXT("under the start speed: as it faces"),
	          FRTSNetSoldierFacing::Update(Start, 1.f, FVector(-8.0, 0.0, 0.0), 20.05), 1.f);
	TestEqual(TEXT("the first read above the start speed is sent as the course, before the send rule counts it as moving"),
	          FMath::Abs(FRTSNetSoldierFacing::Update(Start, 5.f, FVector(-40.0, 0.0, 0.0), 20.1)), 180.f, 0.001f);
	TestEqual(TEXT("and the read at which the send rule counts it as moving"),
	          FMath::Abs(FRTSNetSoldierFacing::Update(Start, 26.6f, FVector(-56.2, 0.0, 0.0), 20.2)), 180.f, 0.001f);
	TestEqual(TEXT("and the next, half turned"),
	          FMath::Abs(FRTSNetSoldierFacing::Update(Start, 157.4f, FVector(-332.0, 0.0, 0.0), 20.4)), 180.f, 0.001f);
	TestEqual(TEXT("and at marching speed"),
	          FMath::Abs(FRTSNetSoldierFacing::Update(Start, 180.f, FVector(-500.0, 0.0, 0.0), 20.6)), 180.f, 0.001f);
	// A soldier that only shuffles has the course of a start for half a second, then none.
	FRTSNetSoldierFacing::FState Shuffle;
	const FVector Shuffling(100.0, 0.0, 0.0);
	TestEqual(TEXT("a shuffle begins like a start"), FRTSNetSoldierFacing::Update(Shuffle, 77.f, Shuffling, 30.0), 0.f, 0.001f);
	TestEqual(TEXT("still within the time a start takes"), FRTSNetSoldierFacing::Update(Shuffle, 77.f, Shuffling, 30.4), 0.f, 0.001f);
	TestEqual(TEXT("after it: no course, as it faces"), FRTSNetSoldierFacing::Update(Shuffle, 77.f, Shuffling, 30.6), 77.f);
	// A soldier that slows down from a march has no start.
	FRTSNetSoldierFacing::FState Slowing;
	FRTSNetSoldierFacing::Update(Slowing, 0.f, MarchingEast, 40.0);
	FRTSNetSoldierFacing::Update(Slowing, 0.f, MarchingEast, 41.0);
	TestEqual(TEXT("slowing through 100 cm/s: as it faces"),
	          FRTSNetSoldierFacing::Update(Slowing, 30.f, FVector(100.0, 0.0, 0.0), 41.1), 30.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetSteppedMotionTest, "RTS.Net.State.SoldierSteppedMotion",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetSteppedMotionTest::RunTest(const FString& Parameters)
{
	const FVector AtTick(1000.0, 2000.0, 90.0);
	const FVector Walking(500.0, 0.0, 0.0);
	const double MovingSpeed = 20.0;
	// A movement that ticks every half second: 0.3 s after a tick the soldier is taken to be 150 cm on.
	TestTrue(TEXT("between two ticks the soldier walks on"),
	         FRTSNetSteppedMotion::GetPositionBetweenTicks(AtTick, Walking, 0.3, 0.5, MovingSpeed)
	         .Equals(FVector(1150.0, 2000.0, 90.0), 0.01));
	TestTrue(TEXT("a late tick is waited for, one interval of walking on from the step and no further"),
	         FRTSNetSteppedMotion::GetPositionBetweenTicks(AtTick, Walking, 0.7, 0.5, MovingSpeed)
	         .Equals(FVector(1250.0, 2000.0, 90.0), 0.01));
	TestTrue(TEXT("a soldier that missed its tick by half an interval is where it stands"),
	         FRTSNetSteppedMotion::GetPositionBetweenTicks(AtTick, Walking, 0.76, 0.5, MovingSpeed).Equals(AtTick, 0.01));
	TestTrue(TEXT("a movement that ticks every frame is read as it is"),
	         FRTSNetSteppedMotion::GetPositionBetweenTicks(AtTick, Walking, 0.3, 0.0, MovingSpeed).Equals(AtTick, 0.01));
	TestTrue(TEXT("a soldier that reports no speed stands"),
	         FRTSNetSteppedMotion::GetPositionBetweenTicks(AtTick, FVector(10.0, 0.0, 0.0), 0.3, 0.5, MovingSpeed)
	         .Equals(AtTick, 0.01));
	TestTrue(TEXT("no time, no step"),
	         FRTSNetSteppedMotion::GetPositionBetweenTicks(AtTick, Walking, 0.0, 0.5, MovingSpeed).Equals(AtTick, 0.01));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetSteppedMotionGameTimeTest, "RTS.Net.State.SoldierSteppedMotion.GameTime",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetSteppedMotionGameTimeTest::RunTest(const FString& Parameters)
{
	const FVector AtTick(1000.0, 2000.0, 90.0);
	const double MovingSpeed = 20.0;
	// Half speed: the soldier walks 500 cm per game second, 250 per wall second, and its half second of game
	// time between two ticks lasts a whole wall second.
	const double HalfSpeed = 0.5;
	const FVector WalkingAtHalfSpeed(250.0, 0.0, 0.0);
	TestTrue(TEXT("0.8 wall seconds are 0.4 game seconds: still between two ticks"),
	         FRTSNetSteppedMotion::GetPositionBetweenTicks(AtTick, WalkingAtHalfSpeed, 0.8, 0.5, MovingSpeed, HalfSpeed)
	         .Equals(FVector(1200.0, 2000.0, 90.0), 0.01));
	TestTrue(TEXT("1.2 wall seconds are 0.6 game seconds: walked one interval, 250 cm"),
	         FRTSNetSteppedMotion::GetPositionBetweenTicks(AtTick, WalkingAtHalfSpeed, 1.2, 0.5, MovingSpeed, HalfSpeed)
	         .Equals(FVector(1250.0, 2000.0, 90.0), 0.01));
	TestTrue(TEXT("1.6 wall seconds are 0.8 game seconds: missed its tick, where it stands"),
	         FRTSNetSteppedMotion::GetPositionBetweenTicks(AtTick, WalkingAtHalfSpeed, 1.6, 0.5, MovingSpeed, HalfSpeed)
	         .Equals(AtTick, 0.01));
	// Double speed: the wait of 0.5 game seconds is over after 0.25 wall seconds.
	const FVector WalkingAtDoubleSpeed(1000.0, 0.0, 0.0);
	// One interval is 0.5 game seconds, 0.25 wall seconds: 250 cm at 1000 cm per wall second.
	TestTrue(TEXT("0.3 wall seconds at double speed are 0.6 game seconds: one interval, 250 cm"),
	         FRTSNetSteppedMotion::GetPositionBetweenTicks(AtTick, WalkingAtDoubleSpeed, 0.3, 0.5, MovingSpeed, 2.0)
	         .Equals(FVector(1250.0, 2000.0, 90.0), 0.01));
	TestTrue(TEXT("0.4 wall seconds at double speed are 0.8 game seconds: where it stands"),
	         FRTSNetSteppedMotion::GetPositionBetweenTicks(AtTick, WalkingAtDoubleSpeed, 0.4, 0.5, MovingSpeed, 2.0)
	         .Equals(AtTick, 0.01));
	TestTrue(TEXT("a paused game: the soldier stands"),
	         FRTSNetSteppedMotion::GetPositionBetweenTicks(AtTick, FVector(500.0, 0.0, 0.0), 0.3, 0.5, MovingSpeed, 0.0)
	         .Equals(AtTick, 0.01));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetSteppedMotionStepIntervalTest, "RTS.Net.State.SoldierSteppedMotion.StepInterval",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetSteppedMotionStepIntervalTest::RunTest(const FString& Parameters)
{
	const FVector Walking(500.0, 0.0, 0.0);
	const double MovingSpeed = 20.0;
	const double FullSpeed = 1.0;
	FRTSNetSteppedMotion::FStep Step;
	TestTrue(TEXT("the first read is a step"), FRTSNetSteppedMotion::GetIsNewStep(Step, FVector(1000.0, 0.0, 0.0)));
	// Out of view: the movement ticks every half second and made a step at 10.0 s.
	FRTSNetSteppedMotion::SetStep(Step, FVector(1000.0, 0.0, 0.0), 10.0, 0.5);
	TestFalse(TEXT("a read at the same place is no step"), FRTSNetSteppedMotion::GetIsNewStep(Step, FVector(1000.0, 0.0, 0.0)));
	// At 10.1 s a player looks at the soldier and the optimizer writes interval zero; the wait that runs goes on
	// until 10.5 s. The feed keeps walking the soldier on with the interval of the step.
	TestTrue(TEXT("0.3 s into the wait, with the component already showing interval zero: 150 cm on"),
	         FRTSNetSteppedMotion::GetPositionAfterStep(Step, Walking, 10.3, MovingSpeed, FullSpeed)
	         .Equals(FVector(1150.0, 0.0, 0.0), 0.01));
	// What reading the component's interval at 10.3 s would have fed: the soldier standing on its step, 150 cm
	// behind, while it reports its walking speed.
	TestTrue(TEXT("the interval the component shows now would feed the soldier as standing"),
	         FRTSNetSteppedMotion::GetPositionBetweenTicks(Step.Position, Walking, 0.3, 0.0, MovingSpeed)
	         .Equals(FVector(1000.0, 0.0, 0.0), 0.01));
	// The wait ends: the soldier steps at 10.5 s and from then on ticks every frame.
	TestTrue(TEXT("the next step is a step"), FRTSNetSteppedMotion::GetIsNewStep(Step, FVector(1250.0, 0.0, 0.0)));
	FRTSNetSteppedMotion::SetStep(Step, FVector(1250.0, 0.0, 0.0), 10.5, 0.0);
	TestTrue(TEXT("a soldier that ticks every frame is read as it is"),
	         FRTSNetSteppedMotion::GetPositionAfterStep(Step, Walking, 10.52, MovingSpeed, FullSpeed)
	         .Equals(FVector(1250.0, 0.0, 0.0), 0.01));
	return true;
}

#endif
