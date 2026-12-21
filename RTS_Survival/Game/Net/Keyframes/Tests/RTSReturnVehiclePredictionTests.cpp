#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "RTS_Survival/Game/Net/State/Tests/RTSNetMoveSenderTestBench.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSReturnVehiclePredictionTest, "RTS.Net.Keyframes.ReturnVehiclePrediction",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSReturnVehiclePredictionTest::RunTest(const FString& Parameters)
{
	using namespace RTSNetMoveSenderTestsPrivate;
	// Berlin Return, host frames 672-673. Model a capped chassis step between the two wall stamps.
	constexpr double HostStamp = 130.781;
	constexpr double RenderStamp = 130.756268;
	constexpr double HostGap = 1.434;
	constexpr double ChassisStep = 1.0 / 30.0;
	constexpr double Speed = 681.0;
	constexpr double GuestFrame = 1.0 / 60.0;
	constexpr int32 BlendFrames = 4;
	constexpr double WireToleranceCm = 3.0;
	constexpr int32 VehicleCount = 1;
	FSenderBench Bench(VehicleCount);
	Bench.NowSeconds = HostStamp - HostGap;
	FRTSUnitMoveState& Vehicle = Bench.States[0];
	Vehicle.Velocity = FVector(Speed, 0.0, 0.0);
	Bench.RunPass();

	Vehicle.TimeSeconds = HostStamp;
	Vehicle.Position += Vehicle.Velocity * ChassisStep;
	Bench.Sender.BeginFrame();
	Bench.Sender.SetUnitState(MakeId(FirstUnitId), Vehicle, true);
	Bench.Sender.RunPass(HostStamp, Bench.Sink);
	const TArray<FSentEntryRead> Entries = Bench.Sink.ReadEntries(*this, Bench.Grid);
	constexpr int32 ExpectedPredictions = 2;
	if (not TestEqual(TEXT("Initial prediction and hitch correction"), Entries.Num(), ExpectedPredictions))
	{
		return false;
	}

	FRTSMoveTimeline Guest;
	Guest.ApplyPrediction(Entries[0].Prediction, Bench.NowSeconds);
	const double CorrectionArrival = RenderStamp - BlendFrames * GuestFrame;
	Guest.ApplyPrediction(Entries[1].Prediction, CorrectionArrival);
	const FRTSMoveSample Drawn = Guest.Evaluate(RenderStamp);
	TestTrue(TEXT("The old forecast cannot pull the guest ahead during correction"),
		Drawn.bIsValid && Drawn.Position.Equals(Vehicle.Position, WireToleranceCm));
	const FRTSMoveSample Next = Guest.Evaluate(HostStamp + HostGap);
	const FVector Expected = Vehicle.Position + Vehicle.Velocity * ChassisStep;
	TestTrue(TEXT("Another slow frame advances by the measured wall distance"),
		Next.bIsValid && Next.Position.Equals(Expected, WireToleranceCm));
	return true;
}

#endif
