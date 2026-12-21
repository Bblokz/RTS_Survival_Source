#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "RTS_Survival/Game/Net/State/RTSNetHostSquads.h"
#include "RTS_Survival/Game/Net/State/Tests/RTSNetMoveSenderTestBench.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSSoldierStallPredictionTest, "RTS.Net.Keyframes.SoldierStallPrediction",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

namespace RTSSoldierStallTests
{
	using namespace RTSNetMoveSenderTestsPrivate;

	constexpr double HostStamp = 7.902;
	constexpr double SpeedCmPerSecond = 500.0;
	constexpr double OffscreenInterval = 0.5;
	constexpr double EveryFrame = 0.0;
	constexpr double WireToleranceCm = 3.0;

	void SendObservation(FSenderBench& Bench, FRTSNetSteppedMotion::FStep& Step, const double Stamp,
	                     const double Interval, const bool bCoop, const double Speed = SpeedCmPerSecond)
	{
		constexpr double NormalTimeScale = 1.0;
		FRTSUnitMoveState State = Bench.States[0];
		State.TimeSeconds = Stamp;
		State.bHasYawRate = true;
		State.Velocity = FVector(0.0, Speed, 0.0);
		Bench.Sender.BeginFrame();
		FRTSNetSteppedMotion::FeedObservation(Bench.Sender, MakeId(FirstUnitId), Step, State, Interval,
		                                     NormalTimeScale, bCoop);
		Bench.Sender.RunPass(Stamp, Bench.Sink);
	}

	void CheckOrdinaryIntervalChange(FAutomationTestBase& Test)
	{
		constexpr int32 SoldierCount = 1;
		constexpr double RunSpeed = 600.0;
		constexpr double StepSeconds = 0.02;
		constexpr int32 FramesBeforeSwitch = 15;
		constexpr double WalkSeconds = FramesBeforeSwitch * StepSeconds;
		FSenderBench Bench(SoldierCount);
		Bench.Sender.SetSettings(FRTSNetHostSquadSetup::MakeSoldierSendSettings());
		FRTSNetSteppedMotion::FStep Step;
		for (int32 Frame = 0; Frame < FramesBeforeSwitch; ++Frame)
		{
			const double Stamp = HostStamp - WalkSeconds + Frame * StepSeconds;
			SendObservation(Bench, Step, Stamp, OffscreenInterval, true, RunSpeed);
		}

		// The camera arrives 180 cm into the forecast, before the pawn has physically stepped.
		const int32 SwitchBatch = Bench.Sink.SentPayloads.Num();
		SendObservation(Bench, Step, HostStamp, EveryFrame, true, RunSpeed);
		const TArray<FSentEntryRead> Entries = Bench.Sink.ReadEntries(Test, Bench.Grid);
		if (Entries.IsEmpty() || Entries.Last().BatchIndex != SwitchBatch || SwitchBatch == 0)
		{
			Test.AddError(TEXT("Expected an initial forecast and a camera transition correction"));
			return;
		}

		FRTSMoveTimeline Guest;
		for (const FSentEntryRead& Entry : Entries)
		{
			Guest.ApplyPrediction(Entry.Prediction, HostStamp);
		}
		Test.TestFalse(TEXT("Normal interval change keeps the timeline"), Entries.Last().Prediction.bIsTeleport);
		const FVector Start = Bench.States[0].Position;
		const FVector Velocity(0.0, RunSpeed, 0.0);
		const FRTSMoveSample Drawn = Guest.Evaluate(HostStamp);
		Test.TestTrue(TEXT("Correction starts at the displayed forecast"),
			Drawn.bIsValid && Drawn.Position.Equals(Start + Velocity * WalkSeconds, WireToleranceCm));
		constexpr double BlendSeconds = FRTSMoveTimeline::DefaultMinBlendSeconds;
		const FRTSMoveSample Corrected = Guest.Evaluate(HostStamp + BlendSeconds);
		Test.TestTrue(TEXT("Blend reaches the resumed movement prediction"),
			Corrected.bIsValid && Corrected.Position.Equals(Start + Velocity * BlendSeconds, WireToleranceCm));
	}

	void CheckRemoteView(FAutomationTestBase& Test, const bool bCoop)
	{
		constexpr int32 SoldierCount = 1;
		constexpr double WaitSeconds = 0.44;
		FSenderBench Bench(SoldierCount);
		Bench.Sender.SetSettings(FRTSNetHostSquadSetup::MakeSoldierSendSettings());
		FRTSNetSteppedMotion::FStep Step;
		SendObservation(Bench, Step, HostStamp - WaitSeconds, OffscreenInterval, bCoop);
		SendObservation(Bench, Step, HostStamp, EveryFrame, bCoop);
		const TArray<FSentEntryRead> Entries = Bench.Sink.ReadEntries(Test, Bench.Grid);
		if (Entries.IsEmpty())
		{
			Test.AddError(TEXT("Missing soldier prediction"));
			return;
		}
		FRTSMoveTimeline Guest;
		for (const FSentEntryRead& Entry : Entries)
		{
			Guest.ApplyPrediction(Entry.Prediction, HostStamp);
		}
		const FRTSMoveSample Drawn = Guest.Evaluate(HostStamp);
		const double WalkAhead = bCoop ? 0.0 : SpeedCmPerSecond * WaitSeconds;
		const FVector Expected = Bench.States[0].Position + FVector(0.0, WalkAhead, 0.0);
		Test.TestTrue(bCoop ? TEXT("Co-op discards the old off-screen forecast after a hitch")
		                   : TEXT("Other matches keep the between-tick walk"),
			Drawn.bIsValid && Drawn.Position.Equals(Expected, WireToleranceCm));
	}
}

bool FRTSSoldierStallPredictionTest::RunTest(const FString& Parameters)
{
	using namespace RTSSoldierStallTests;
	using namespace RTSNetMoveSenderTestsPrivate;
	CheckOrdinaryIntervalChange(*this);
	CheckRemoteView(*this, true);
	CheckRemoteView(*this, false);

	// Model the Berlin skip lead with 95 cm of actual travel against a 220 cm forecast.
	constexpr double HostGap = 0.44;
	constexpr double RenderStamp = 7.863;
	constexpr double TravelCm = 95.0;
	constexpr int32 SoldierCount = 1;
	constexpr int32 ExpectedPredictions = 2;
	FSenderBench Bench(SoldierCount);
	Bench.Sender.SetSettings(FRTSNetHostSquadSetup::MakeSoldierSendSettings());
	FRTSNetSteppedMotion::FStep Step;
	SendObservation(Bench, Step, HostStamp - HostGap, EveryFrame, true);
	Bench.States[0].Position.Y += TravelCm;
	SendObservation(Bench, Step, HostStamp, EveryFrame, true);
	const TArray<FSentEntryRead> Entries = Bench.Sink.ReadEntries(*this, Bench.Grid);
	if (not TestEqual(TEXT("Initial prediction and stall correction"), Entries.Num(), ExpectedPredictions))
	{
		return false;
	}
	FRTSMoveTimeline Guest;
	Guest.ApplyPrediction(Entries[0].Prediction, HostStamp - HostGap);
	Guest.ApplyPrediction(Entries[1].Prediction, RenderStamp);
	const FRTSMoveSample Drawn = Guest.Evaluate(RenderStamp);
	TestTrue(TEXT("No blend from the stale forecast"),
		Drawn.bIsValid && Drawn.Position.Equals(Bench.States[0].Position, WireToleranceCm));
	const FRTSMoveSample Next = Guest.Evaluate(HostStamp + HostGap);
	const FVector Expected = Bench.States[0].Position + FVector(0.0, TravelCm, 0.0);
	TestTrue(TEXT("Another slow frame advances by the measured wall distance"),
		Next.bIsValid && Next.Position.Equals(Expected, WireToleranceCm));
	return true;
}

#endif
