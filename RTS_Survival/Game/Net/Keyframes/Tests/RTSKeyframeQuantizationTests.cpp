// Copyright (C) Bas Blokzijl - All rights reserved.

// QA for the wire form of keyframe data: every value comes back within its stated error, edges are clamped.
#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include <limits>

#include "Misc/AutomationTest.h"
#include "RTS_Survival/Game/Net/Keyframes/RTSKeyframeQuantization.h"
#include "RTS_Survival/Game/Net/Keyframes/Tests/RTSKeyframeTestHelpers.h"

namespace RTSKeyframeQuantizationTestsPrivate
{
	// Room for the rounding of the arithmetic itself on top of a stated error.
	constexpr double Epsilon = 0.000001;
	constexpr float YawEpsilon = 0.0001f;
	constexpr uint32 Seed = 771177;
	constexpr int32 NumRandomValues = 2000;

	// A map of 2 km x 2 km around the origin with 300 m between its lowest and highest ground.
	const FVector MapMin(-100000.0, -100000.0, -5000.0);
	const FVector MapMax(100000.0, 100000.0, 25000.0);

	/** The same numbers every run. */
	struct FTestRandom
	{
		uint32 State = Seed;

		double GetFraction()
		{
			State = State * 1664525u + 1013904223u;
			return static_cast<double>(State >> 8) / 16777216.0;
		}

		double GetInRange(const double Min, const double Max) { return Min + (Max - Min) * GetFraction(); }
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSKeyframeQuantizePositionTest, "RTS.Net.Keyframes.Quantization.Position",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSKeyframeQuantizePositionTest::RunTest(const FString& Parameters)
{
	using namespace RTSKeyframeTestHelpers;
	using namespace RTSKeyframeQuantizationTestsPrivate;
	constexpr float StepXYCm = 2.f;
	constexpr float StepZCm = 4.f;
	FRTSWirePositionGrid Grid;
	FRTSPackedPosition Packed;
	TestFalse(TEXT("A grid that was not set up packs nothing"), Grid.Pack(FVector::ZeroVector, Packed));
	TestTrue(TEXT("Init accepts a map box"), Grid.Init(MapMin, MapMax, StepXYCm, StepZCm));

	// 200 000 cm in steps of 2 cm: 100 001 values, 17 bits. 30 000 cm in steps of 4 cm: 7 501 values, 13 bits.
	TestEqual(TEXT("X needs 17 bits"), Grid.GetBitsX(), 17);
	TestEqual(TEXT("Y needs 17 bits"), Grid.GetBitsY(), 17);
	TestEqual(TEXT("Z needs 13 bits"), Grid.GetBitsZ(), 13);
	TestEqual(TEXT("A position needs 47 bits"), Grid.GetPositionBits(), 47);
	TestNear(*this, TEXT("Max error along X or Y is half a step"), Grid.GetMaxErrorXYCm(), 1.0, Epsilon);
	TestNear(*this, TEXT("Max error along Z is half a step"), Grid.GetMaxErrorZCm(), 2.0, Epsilon);

	FTestRandom Random;
	double LargestErrorXY = 0.0;
	double LargestErrorZ = 0.0;
	bool bAllInside = true;
	for (int32 Index = 0; Index < NumRandomValues; ++Index)
	{
		const FVector Position(Random.GetInRange(MapMin.X, MapMax.X), Random.GetInRange(MapMin.Y, MapMax.Y),
		                       Random.GetInRange(MapMin.Z, MapMax.Z));
		bAllInside = Grid.Pack(Position, Packed) && bAllInside;
		const FVector RoundTrip = Grid.Unpack(Packed);
		LargestErrorXY = FMath::Max3(LargestErrorXY, FMath::Abs(RoundTrip.X - Position.X),
		                             FMath::Abs(RoundTrip.Y - Position.Y));
		LargestErrorZ = FMath::Max(LargestErrorZ, FMath::Abs(RoundTrip.Z - Position.Z));
	}
	TestTrue(TEXT("Positions in the box are reported as inside"), bAllInside);
	TestAtMost(*this, TEXT("X and Y come back within half a step"), LargestErrorXY,
	           Grid.GetMaxErrorXYCm() + Epsilon);
	TestAtMost(*this, TEXT("Z comes back within half a step"), LargestErrorZ, Grid.GetMaxErrorZCm() + Epsilon);

	TestTrue(TEXT("The lowest corner is inside"), Grid.Pack(MapMin, Packed));
	TestNearPosition(*this, TEXT("The lowest corner comes back exactly"), Grid.Unpack(Packed), MapMin, Epsilon);
	TestTrue(TEXT("The highest corner is inside"), Grid.Pack(MapMax, Packed));
	TestNearPosition(*this, TEXT("The highest corner comes back exactly"), Grid.Unpack(Packed), MapMax, Epsilon);

	// Outside the box: reported, and moved onto the box.
	TestFalse(TEXT("A position outside the box is reported"),
	          Grid.Pack(FVector(500000.0, -500000.0, 1.0e12), Packed));
	TestNearPosition(*this, TEXT("A position outside the box lands on the box"), Grid.Unpack(Packed),
	                 FVector(MapMax.X, MapMin.Y, MapMax.Z), Epsilon);
	const double NotANumber = std::numeric_limits<double>::quiet_NaN();
	TestFalse(TEXT("A position that is not a number is reported"),
	          Grid.Pack(FVector(NotANumber, 0.0, 0.0), Packed));
	Packed.X = (std::numeric_limits<uint32>::max)();
	TestNear(*this, TEXT("Steps past the box read as the box edge"), Grid.Unpack(Packed).X, MapMax.X, Epsilon);

	FRTSWirePositionGrid BadGrid;
	TestFalse(TEXT("Init refuses a box that is inside out"), BadGrid.Init(MapMax, MapMin));
	TestFalse(TEXT("Init refuses a step of zero"), BadGrid.Init(MapMin, MapMax, 0.f, StepZCm));
	TestFalse(TEXT("Init refuses a box that needs more than 31 bits"),
	          BadGrid.Init(FVector(-1.0e12), FVector(1.0e12), StepXYCm, StepZCm));
	TestFalse(TEXT("A refused grid stays unset"), BadGrid.GetIsInitialized());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSKeyframeQuantizeYawTimeTest, "RTS.Net.Keyframes.Quantization.YawTimeProgress",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSKeyframeQuantizeYawTimeTest::RunTest(const FString& Parameters)
{
	using namespace RTSKeyframeTestHelpers;
	using namespace RTSKeyframeQuantizationTestsPrivate;
	FTestRandom Random;
	float LargestYawError = 0.f;
	double LargestTimeError = 0.0;
	float LargestProgressError = 0.f;
	constexpr double TwoHoursSeconds = 7200.0;
	for (int32 Index = 0; Index < NumRandomValues; ++Index)
	{
		const float Yaw = static_cast<float>(Random.GetInRange(-720.0, 720.0));
		const float YawRoundTrip = FRTSKeyframeWire::UnpackYaw(FRTSKeyframeWire::PackYaw(Yaw));
		LargestYawError = FMath::Max(LargestYawError, FMath::Abs(FRotator3f::NormalizeAxis(YawRoundTrip - Yaw)));

		const double Time = Random.GetInRange(0.0, TwoHoursSeconds);
		const double TimeRoundTrip = FRTSKeyframeWire::UnpackTime(FRTSKeyframeWire::PackTime(Time));
		LargestTimeError = FMath::Max(LargestTimeError, FMath::Abs(TimeRoundTrip - Time));

		const float Progress = static_cast<float>(Random.GetFraction());
		const float ProgressRoundTrip = FRTSKeyframeWire::UnpackProgress(FRTSKeyframeWire::PackProgress(Progress));
		LargestProgressError = FMath::Max(LargestProgressError, FMath::Abs(ProgressRoundTrip - Progress));
	}
	TestAtMost(*this, TEXT("Yaw comes back within half a step of 1/65536 turn"), LargestYawError,
	           FRTSKeyframeWire::MaxYawErrorDegrees + YawEpsilon);
	TestAtMost(*this, TEXT("Time comes back within half a millisecond"), LargestTimeError,
	           FRTSKeyframeWire::MaxTimeErrorSeconds + Epsilon);
	TestAtMost(*this, TEXT("Progress comes back within half a step of 1/65535"), LargestProgressError,
	           FRTSKeyframeWire::MaxProgressError + Epsilon);

	// Yaw edges: a full turn is zero, just below a full turn wraps to zero instead of overflowing.
	TestEqual(TEXT("Yaw 0 packs to 0"), static_cast<int32>(FRTSKeyframeWire::PackYaw(0.f)), 0);
	TestEqual(TEXT("Yaw 360 packs to 0"), static_cast<int32>(FRTSKeyframeWire::PackYaw(360.f)), 0);
	TestEqual(TEXT("Yaw just below 360 wraps to 0"), static_cast<int32>(FRTSKeyframeWire::PackYaw(359.999f)), 0);
	TestEqual(TEXT("Yaw 180 packs to half the range"), static_cast<int32>(FRTSKeyframeWire::PackYaw(180.f)), 32768);
	TestEqual(TEXT("Yaw -90 packs like 270"), static_cast<int32>(FRTSKeyframeWire::PackYaw(-90.f)), 49152);
	TestNear(*this, TEXT("Yaw 270 unpacks to -90"), FRTSKeyframeWire::UnpackYaw(49152), -90.0, YawEpsilon);
	TestEqual(TEXT("A yaw that is not a number packs to 0"),
	          static_cast<int32>(FRTSKeyframeWire::PackYaw(std::numeric_limits<float>::quiet_NaN())), 0);

	// Time edges.
	TestTrue(TEXT("Time 0 packs to 0"), FRTSKeyframeWire::PackTime(0.0) == 0u);
	TestTrue(TEXT("A negative time packs to 0"), FRTSKeyframeWire::PackTime(-5.0) == 0u);
	TestTrue(TEXT("1.2346 s packs to 1235 ms"), FRTSKeyframeWire::PackTime(1.2346) == 1235u);
	TestTrue(TEXT("A time past the range packs to the maximum"),
	         FRTSKeyframeWire::PackTime(1.0e12) == (std::numeric_limits<uint32>::max)());
	TestTrue(TEXT("A time that is not a number packs to 0"),
	         FRTSKeyframeWire::PackTime(std::numeric_limits<double>::quiet_NaN()) == 0u);
	TestNear(*this, TEXT("The largest time is about 49.7 days"),
	         FRTSKeyframeWire::UnpackTime((std::numeric_limits<uint32>::max)()), FRTSKeyframeWire::MaxTimeSeconds,
	         Epsilon);

	// Progress edges.
	TestEqual(TEXT("Progress 1 packs to the maximum"), static_cast<int32>(FRTSKeyframeWire::PackProgress(1.f)),
	          65535);
	TestEqual(TEXT("Progress above 1 is clamped"), static_cast<int32>(FRTSKeyframeWire::PackProgress(3.f)), 65535);
	TestEqual(TEXT("Negative progress is clamped"), static_cast<int32>(FRTSKeyframeWire::PackProgress(-1.f)), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSKeyframeQuantizeKeyframeTest, "RTS.Net.Keyframes.Quantization.KeyframeAndTimer",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSKeyframeQuantizeKeyframeTest::RunTest(const FString& Parameters)
{
	using namespace RTSKeyframeTestHelpers;
	using namespace RTSKeyframeQuantizationTestsPrivate;
	FRTSWirePositionGrid Grid;
	Grid.Init(MapMin, MapMax);
	// 17 + 17 + 14 bits of position at the default step of 2 cm, 32 of time, 16 of yaw.
	TestEqual(TEXT("A keyframe is 96 bits on this map"), FRTSKeyframeWire::GetKeyframeBits(Grid), 96);
	TestEqual(TEXT("A timer prediction is 81 bits"), FRTSKeyframeWire::TimerPredictionBits, 81);

	const FRTSMoveKeyframe Keyframe = MakeKeyframe(1234.56789, FVector(12345.67, -54321.09, 777.77), -123.456f);
	FRTSPackedMoveKeyframe Packed;
	TestTrue(TEXT("A keyframe on the map packs as it is"),
	         FRTSKeyframeWire::PackKeyframe(Keyframe, Grid, Packed).GetIsExact());
	const FRTSMoveKeyframe RoundTrip = FRTSKeyframeWire::UnpackKeyframe(Packed, Grid);
	TestNear(*this, TEXT("Keyframe time within half a millisecond"), RoundTrip.TimeSeconds, Keyframe.TimeSeconds,
	         FRTSKeyframeWire::MaxTimeErrorSeconds + Epsilon);
	TestAtMost(*this, TEXT("Keyframe X within half a step"), FMath::Abs(RoundTrip.Position.X - Keyframe.Position.X),
	           Grid.GetMaxErrorXYCm() + Epsilon);
	TestAtMost(*this, TEXT("Keyframe Y within half a step"), FMath::Abs(RoundTrip.Position.Y - Keyframe.Position.Y),
	           Grid.GetMaxErrorXYCm() + Epsilon);
	TestAtMost(*this, TEXT("Keyframe Z within half a step"), FMath::Abs(RoundTrip.Position.Z - Keyframe.Position.Z),
	           Grid.GetMaxErrorZCm() + Epsilon);
	TestNear(*this, TEXT("Keyframe yaw within half a step"), RoundTrip.YawDegrees, Keyframe.YawDegrees,
	         FRTSKeyframeWire::MaxYawErrorDegrees + YawEpsilon);

	// What the host keeps is what the client gets: a second trip over the wire changes nothing.
	const FRTSMoveKeyframe SecondTrip = FRTSKeyframeWire::RoundTripKeyframe(RoundTrip, Grid);
	TestNear(*this, TEXT("A received time packs to itself"), SecondTrip.TimeSeconds, RoundTrip.TimeSeconds, Epsilon);
	TestNearPosition(*this, TEXT("A received position packs to itself"), SecondTrip.Position, RoundTrip.Position,
	                 Epsilon);
	TestNear(*this, TEXT("A received yaw packs to itself"), SecondTrip.YawDegrees, RoundTrip.YawDegrees,
	         YawEpsilon);

	FRTSMovePrediction Prediction;
	Prediction.AddKeyframe(Keyframe);
	Prediction.AddKeyframe(MakeKeyframe(1236.0, FVector(13000.0, -54000.0, 800.0), -100.f));
	const FRTSMovePrediction PredictionRoundTrip = FRTSKeyframeWire::RoundTripPrediction(Prediction, Grid);
	TestEqual(TEXT("A prediction keeps its keyframes over the wire"), PredictionRoundTrip.NumKeyframes, 2);
	TestNear(*this, TEXT("A prediction keeps its end over the wire"), PredictionRoundTrip.GetEndTime(), 1236.0,
	         FRTSKeyframeWire::MaxTimeErrorSeconds + Epsilon);

	// Timers: running and paused.
	constexpr double TimerTolerance = 0.001;
	const FRTSTimerPrediction Running = FRTSTimerPrediction::MakeRunning(100.25, 160.75, 0.3f);
	const FRTSTimerPrediction RunningRoundTrip = FRTSKeyframeWire::UnpackTimer(FRTSKeyframeWire::PackTimer(Running));
	TestFalse(TEXT("A running timer arrives running"), RunningRoundTrip.GetIsPaused());
	TestNear(*this, TEXT("A running timer reads the same over the wire"), RunningRoundTrip.GetProgressAt(130.0),
	         Running.GetProgressAt(130.0), TimerTolerance);
	TestNear(*this, TEXT("A running timer keeps its end over the wire"), RunningRoundTrip.GetEndTime(), 160.75,
	         FRTSKeyframeWire::MaxTimeErrorSeconds + Epsilon);

	const FRTSTimerPrediction Paused = FRTSTimerPrediction::MakePaused(200.0, 0.6f, 12.5);
	const FRTSTimerPrediction PausedRoundTrip = FRTSKeyframeWire::UnpackTimer(FRTSKeyframeWire::PackTimer(Paused));
	TestTrue(TEXT("A paused timer arrives paused"), PausedRoundTrip.GetIsPaused());
	TestNear(*this, TEXT("A paused timer keeps its progress over the wire"), PausedRoundTrip.GetProgressAt(500.0),
	         0.6, TimerTolerance);
	TestNear(*this, TEXT("A paused timer keeps its time left over the wire"),
	         PausedRoundTrip.GetRemainingSecondsAt(500.0), 12.5, TimerTolerance);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSKeyframeQuantizeInfiniteStepTest,
                                 "RTS.Net.Keyframes.Quantization.InfiniteStepRefused",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSKeyframeQuantizeInfiniteStepTest::RunTest(const FString& Parameters)
{
	using namespace RTSKeyframeTestHelpers;
	using namespace RTSKeyframeQuantizationTestsPrivate;
	constexpr float StepCm = 2.f;
	const float InfiniteStep = std::numeric_limits<float>::infinity();
	const float NotANumber = std::numeric_limits<float>::quiet_NaN();
	FRTSWirePositionGrid Grid;
	// With an infinite step every position would be step zero: the whole map one point.
	TestFalse(TEXT("Init refuses an infinite XY step"), Grid.Init(MapMin, MapMax, InfiniteStep, StepCm));
	TestFalse(TEXT("Init refuses an infinite Z step"), Grid.Init(MapMin, MapMax, StepCm, InfiniteStep));
	TestFalse(TEXT("Init refuses a step that is not a number"), Grid.Init(MapMin, MapMax, NotANumber, StepCm));
	TestFalse(TEXT("Init refuses a corner that is not finite"),
	          Grid.Init(MapMin, FVector(std::numeric_limits<double>::infinity(), MapMax.Y, MapMax.Z)));
	TestFalse(TEXT("A refused grid stays unset"), Grid.GetIsInitialized());

	// A grid that was not set up has no box: nothing is moved and nothing counts as outside.
	bool bWasOutside = true;
	const FVector FarAway(1.0e9, 0.0, 0.0);
	TestNearPosition(*this, TEXT("Without a box a position stays where it is"),
	                 Grid.ClampToBox(FarAway, bWasOutside), FarAway, Epsilon);
	TestFalse(TEXT("Without a box nothing is outside"), bWasOutside);

	TestTrue(TEXT("Init accepts the map box after refused tries"), Grid.Init(MapMin, MapMax));
	const FVector Above(100.0, 200.0, MapMax.Z + 1000.0);
	TestNearPosition(*this, TEXT("A position above the box is moved onto its top"),
	                 Grid.ClampToBox(Above, bWasOutside), FVector(100.0, 200.0, MapMax.Z), Epsilon);
	TestTrue(TEXT("A position above the box is reported outside"), bWasOutside);
	const FVector Inside(100.0, 200.0, 300.0);
	TestNearPosition(*this, TEXT("A position in the box stays where it is"), Grid.ClampToBox(Inside, bWasOutside),
	                 Inside, Epsilon);
	TestFalse(TEXT("A position in the box is not outside"), bWasOutside);

	// A keyframe outside the box is packed onto the box, and the report says so.
	FRTSPackedMoveKeyframe Packed;
	const FRTSKeyframePackReport Report = FRTSKeyframeWire::PackKeyframe(MakeKeyframe(10.0, Above, 0.f), Grid, Packed);
	TestTrue(TEXT("Packing a keyframe outside the box reports it"), Report.bPositionOutsideBox);
	TestFalse(TEXT("Its time is in range"), Report.bTimeOutOfRange);
	FRTSMovePrediction Prediction;
	Prediction.AddKeyframe(MakeKeyframe(10.0, Inside, 0.f));
	Prediction.AddKeyframe(MakeKeyframe(11.0, Above, 0.f));
	Prediction.Sequence = 4711;
	Prediction.Epoch = 201;
	Prediction.bIsTeleport = true;
	FRTSKeyframePackReport PredictionReport;
	const FRTSMovePrediction OnWire = FRTSKeyframeWire::RoundTripPrediction(Prediction, Grid, &PredictionReport);
	TestTrue(TEXT("A prediction with one keyframe outside the box reports it"), PredictionReport.bPositionOutsideBox);
	TestEqual(TEXT("A prediction keeps its sequence number over the wire"), static_cast<int32>(OnWire.Sequence), 4711);
	TestEqual(TEXT("A prediction keeps its epoch over the wire"), static_cast<int32>(OnWire.Epoch), 201);
	TestTrue(TEXT("A prediction keeps its teleport flag over the wire"), OnWire.bIsTeleport);
	// 16 bits of sequence, 8 of epoch, the teleport flag and 2 bits of count, then 96 bits per keyframe.
	TestEqual(TEXT("A prediction of two keyframes is 219 bits on this map"),
	          FRTSKeyframeWire::GetPredictionBits(Grid, 2), 219);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSKeyframeQuantizeNegativeTimeTest, "RTS.Net.Keyframes.Quantization.NegativeTime",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSKeyframeQuantizeNegativeTimeTest::RunTest(const FString& Parameters)
{
	using namespace RTSKeyframeTestHelpers;
	using namespace RTSKeyframeQuantizationTestsPrivate;
	uint32 Milliseconds = 1;
	TestFalse(TEXT("A negative time does not fit and says so"), FRTSKeyframeWire::PackTimeChecked(-2.5, Milliseconds));
	TestEqual(TEXT("A negative time packs to the nearest time that fits"), static_cast<int32>(Milliseconds), 0);
	TestFalse(TEXT("A time that is not a number does not fit"),
	          FRTSKeyframeWire::PackTimeChecked(std::numeric_limits<double>::quiet_NaN(), Milliseconds));
	TestFalse(TEXT("A time past the range does not fit"),
	          FRTSKeyframeWire::PackTimeChecked(FRTSKeyframeWire::MaxTimeSeconds + 10.0, Milliseconds));
	TestTrue(TEXT("A time past the range packs to the last time that fits"),
	         Milliseconds == (std::numeric_limits<uint32>::max)());
	TestTrue(TEXT("Time zero fits"), FRTSKeyframeWire::PackTimeChecked(0.0, Milliseconds));
	TestTrue(TEXT("An ordinary time fits"), FRTSKeyframeWire::PackTimeChecked(1234.5, Milliseconds));
	TestEqual(TEXT("An ordinary time packs to its milliseconds"), static_cast<int32>(Milliseconds), 1234500);

	FRTSWirePositionGrid Grid;
	Grid.Init(MapMin, MapMax);
	FRTSPackedMoveKeyframe Packed;
	const FRTSKeyframePackReport Report = FRTSKeyframeWire::PackKeyframe(
		MakeKeyframe(-1.0, FVector::ZeroVector, 0.f), Grid, Packed);
	TestTrue(TEXT("Packing a keyframe with a negative time reports it"), Report.bTimeOutOfRange);
	TestFalse(TEXT("Its position is in the box"), Report.bPositionOutsideBox);

	// The send decision never lets such a keyframe out: before match time zero nothing is sent.
	constexpr int32 NumTicksBeforeStart = 50;
	constexpr int32 NumTicks = 60;
	constexpr double HostTickSeconds = 0.1;
	const FVector Velocity(300.0, 0.0, 0.0);
	FTestHostSender Host;
	for (int32 Tick = 0; Tick <= NumTicks; ++Tick)
	{
		const double Time = (Tick - NumTicksBeforeStart) * HostTickSeconds;
		const bool bSent = Host.Tick(MakeUnitStateWithYawRate(Time, Velocity * (Tick * HostTickSeconds), 0.f,
		                                                      Velocity, 0.f));
		const bool bWasRefused = Host.LastDecision.Reason == ERTSKeyframeSendReason::RefusedTimeOutOfRange;
		if (Tick < NumTicksBeforeStart && (bSent || not bWasRefused))
		{
			AddError(FString::Printf(TEXT("Tick %d: before time zero the decision refuses"), Tick));
		}
	}
	TestEqual(TEXT("Every tick before time zero was refused"), Host.NumRefused, NumTicksBeforeStart);
	TestEqual(TEXT("From time zero on the unit is sent once"), Host.NumSends, 1);
	TestNear(*this, TEXT("The first keyframe sent is at time zero, not a negative time moved there"),
	         Host.Record.LastSent.GetFirstTime(), 0.0, Epsilon);
	return true;
}

#endif
