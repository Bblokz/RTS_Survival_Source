// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTSKeyframeQuantization.h"

namespace RTSKeyframeQuantizationPrivate
{
	constexpr int32 NumAxes = 3;
	constexpr int32 AxisZ = 2;
	// An axis fits a uint32 with room to spare.
	constexpr double MaxStepsPerAxis = 2147483647.0;
	constexpr double MillisecondsPerSecond = 1000.0;
	constexpr double MaxMilliseconds = 4294967295.0;
	constexpr float DegreesPerTurn = 360.f;
	constexpr float YawStepsPerTurn = 65536.f;
	constexpr int32 YawStepMask = 0xFFFF;
	constexpr float MaxPackedProgress = 65535.f;
}

bool FRTSWirePositionGrid::Init(const FVector& MinCorner, const FVector& MaxCorner, const float StepXYCm,
                                const float StepZCm)
{
	using namespace RTSKeyframeQuantizationPrivate;
	bM_IsInitialized = false;
	const double Min[NumAxes] = {MinCorner.X, MinCorner.Y, MinCorner.Z};
	const double Max[NumAxes] = {MaxCorner.X, MaxCorner.Y, MaxCorner.Z};
	uint32 MaxSteps[NumAxes] = {0, 0, 0};
	double Step[NumAxes] = {0.0, 0.0, 0.0};
	for (int32 Axis = 0; Axis < NumAxes; ++Axis)
	{
		Step[Axis] = static_cast<double>(Axis == AxisZ ? StepZCm : StepXYCm);
		const double Extent = Max[Axis] - Min[Axis];
		// Written so that a value that is not a number fails too. An infinite step would make every position one
		// and the same step.
		const bool bIsUsableStep = Step[Axis] > 0.0 && FMath::IsFinite(Step[Axis]);
		const bool bIsUsableExtent = Extent >= 0.0 && FMath::IsFinite(Min[Axis]) && FMath::IsFinite(Max[Axis]);
		if (not bIsUsableStep || not bIsUsableExtent)
		{
			return false;
		}
		const double StepsNeeded = FMath::CeilToDouble(Extent / Step[Axis]);
		if (not (StepsNeeded <= MaxStepsPerAxis))
		{
			return false;
		}
		MaxSteps[Axis] = static_cast<uint32>(StepsNeeded);
	}
	for (int32 Axis = 0; Axis < NumAxes; ++Axis)
	{
		M_Min[Axis] = Min[Axis];
		M_Step[Axis] = Step[Axis];
		M_MaxSteps[Axis] = MaxSteps[Axis];
		// Values 0..MaxSteps need this many bits; an axis without extent needs none.
		M_Bits[Axis] = static_cast<int32>(FMath::CeilLogTwo(MaxSteps[Axis] + 1));
	}
	bM_IsInitialized = true;
	return true;
}

uint32 FRTSWirePositionGrid::PackAxis(const double Value, const int32 Axis, bool& bOutInside) const
{
	const double MaxSteps = static_cast<double>(M_MaxSteps[Axis]);
	const double Steps = FMath::RoundToDouble((Value - M_Min[Axis]) / M_Step[Axis]);
	// False for a value that is not a number as well.
	bOutInside = Steps >= 0.0 && Steps <= MaxSteps;
	if (not (Steps > 0.0))
	{
		return 0;
	}
	return static_cast<uint32>(FMath::Min(Steps, MaxSteps));
}

double FRTSWirePositionGrid::UnpackAxis(const uint32 Steps, const int32 Axis) const
{
	return M_Min[Axis] + static_cast<double>(FMath::Min(Steps, M_MaxSteps[Axis])) * M_Step[Axis];
}

bool FRTSWirePositionGrid::Pack(const FVector& Position, FRTSPackedPosition& OutPacked) const
{
	OutPacked = FRTSPackedPosition();
	if (not bM_IsInitialized)
	{
		return false;
	}
	bool bInsideX = false;
	bool bInsideY = false;
	bool bInsideZ = false;
	OutPacked.X = PackAxis(Position.X, 0, bInsideX);
	OutPacked.Y = PackAxis(Position.Y, 1, bInsideY);
	OutPacked.Z = PackAxis(Position.Z, 2, bInsideZ);
	return bInsideX && bInsideY && bInsideZ;
}

FVector FRTSWirePositionGrid::Unpack(const FRTSPackedPosition& Packed) const
{
	if (not bM_IsInitialized)
	{
		return FVector::ZeroVector;
	}
	return FVector(UnpackAxis(Packed.X, 0), UnpackAxis(Packed.Y, 1), UnpackAxis(Packed.Z, 2));
}

FVector FRTSWirePositionGrid::GetMaxCorner() const
{
	return FVector(M_Min[0] + static_cast<double>(M_MaxSteps[0]) * M_Step[0],
	               M_Min[1] + static_cast<double>(M_MaxSteps[1]) * M_Step[1],
	               M_Min[2] + static_cast<double>(M_MaxSteps[2]) * M_Step[2]);
}

FVector FRTSWirePositionGrid::ClampToBox(const FVector& Position, bool& bOutWasOutside) const
{
	bOutWasOutside = false;
	if (not bM_IsInitialized)
	{
		return Position;
	}
	const double Values[RTSKeyframeQuantizationPrivate::NumAxes] = {Position.X, Position.Y, Position.Z};
	double Clamped[RTSKeyframeQuantizationPrivate::NumAxes] = {0.0, 0.0, 0.0};
	for (int32 Axis = 0; Axis < RTSKeyframeQuantizationPrivate::NumAxes; ++Axis)
	{
		const double Low = M_Min[Axis];
		const double High = M_Min[Axis] + static_cast<double>(M_MaxSteps[Axis]) * M_Step[Axis];
		// False for a value that is not a number as well.
		const bool bIsInside = Values[Axis] >= Low && Values[Axis] <= High;
		bOutWasOutside = bOutWasOutside || not bIsInside;
		Clamped[Axis] = Values[Axis] > High ? High : (Values[Axis] > Low ? Values[Axis] : Low);
	}
	return FVector(Clamped[0], Clamped[1], Clamped[2]);
}

bool FRTSKeyframeWire::PackTimeChecked(const double SecondsSinceMatchStart, uint32& OutMilliseconds)
{
	using namespace RTSKeyframeQuantizationPrivate;
	const double Milliseconds = FMath::RoundToDouble(SecondsSinceMatchStart * MillisecondsPerSecond);
	// Catches negative times and a value that is not a number.
	if (not (Milliseconds >= 0.0))
	{
		OutMilliseconds = 0;
		return false;
	}
	OutMilliseconds = static_cast<uint32>(FMath::Min(Milliseconds, MaxMilliseconds));
	return Milliseconds <= MaxMilliseconds;
}

uint32 FRTSKeyframeWire::PackTime(const double SecondsSinceMatchStart)
{
	uint32 Milliseconds = 0;
	PackTimeChecked(SecondsSinceMatchStart, Milliseconds);
	return Milliseconds;
}

double FRTSKeyframeWire::UnpackTime(const uint32 Milliseconds)
{
	return static_cast<double>(Milliseconds) / RTSKeyframeQuantizationPrivate::MillisecondsPerSecond;
}

uint16 FRTSKeyframeWire::PackYaw(const float YawDegrees)
{
	using namespace RTSKeyframeQuantizationPrivate;
	if (not FMath::IsFinite(YawDegrees))
	{
		return 0;
	}
	// 0 <= turn fraction < 1; a yaw just below a full turn rounds up to 65536, which the mask wraps to 0.
	const float PositiveYaw = FRotator3f::ClampAxis(YawDegrees);
	const int32 Steps = FMath::RoundToInt32(PositiveYaw * (YawStepsPerTurn / DegreesPerTurn));
	return static_cast<uint16>(Steps & YawStepMask);
}

float FRTSKeyframeWire::UnpackYaw(const uint16 PackedYaw)
{
	using namespace RTSKeyframeQuantizationPrivate;
	return FRotator3f::NormalizeAxis(static_cast<float>(PackedYaw) * (DegreesPerTurn / YawStepsPerTurn));
}

uint16 FRTSKeyframeWire::PackProgress(const float Progress)
{
	using namespace RTSKeyframeQuantizationPrivate;
	if (not FMath::IsFinite(Progress))
	{
		return 0;
	}
	const float Clamped = FMath::Clamp(Progress, 0.f, 1.f);
	return static_cast<uint16>(FMath::RoundToInt32(Clamped * MaxPackedProgress));
}

float FRTSKeyframeWire::UnpackProgress(const uint16 PackedProgress)
{
	return static_cast<float>(PackedProgress) / RTSKeyframeQuantizationPrivate::MaxPackedProgress;
}

FRTSKeyframePackReport FRTSKeyframeWire::PackKeyframe(const FRTSMoveKeyframe& Keyframe,
                                                      const FRTSWirePositionGrid& Grid,
                                                      FRTSPackedMoveKeyframe& OutPacked)
{
	FRTSKeyframePackReport Report;
	Report.bTimeOutOfRange = not PackTimeChecked(Keyframe.TimeSeconds, OutPacked.TimeMilliseconds);
	OutPacked.Yaw = PackYaw(Keyframe.YawDegrees);
	Report.bPositionOutsideBox = not Grid.Pack(Keyframe.Position, OutPacked.Position);
	return Report;
}

FRTSMoveKeyframe FRTSKeyframeWire::UnpackKeyframe(const FRTSPackedMoveKeyframe& Packed,
                                                  const FRTSWirePositionGrid& Grid)
{
	FRTSMoveKeyframe Keyframe;
	Keyframe.TimeSeconds = UnpackTime(Packed.TimeMilliseconds);
	Keyframe.Position = Grid.Unpack(Packed.Position);
	Keyframe.YawDegrees = UnpackYaw(Packed.Yaw);
	return Keyframe;
}

FRTSMoveKeyframe FRTSKeyframeWire::RoundTripKeyframe(const FRTSMoveKeyframe& Keyframe,
                                                     const FRTSWirePositionGrid& Grid,
                                                     FRTSKeyframePackReport* OutReport)
{
	FRTSPackedMoveKeyframe Packed;
	const FRTSKeyframePackReport Report = PackKeyframe(Keyframe, Grid, Packed);
	if (OutReport != nullptr)
	{
		OutReport->bPositionOutsideBox = OutReport->bPositionOutsideBox || Report.bPositionOutsideBox;
		OutReport->bTimeOutOfRange = OutReport->bTimeOutOfRange || Report.bTimeOutOfRange;
	}
	return UnpackKeyframe(Packed, Grid);
}

FRTSMovePrediction FRTSKeyframeWire::RoundTripPrediction(const FRTSMovePrediction& Prediction,
                                                         const FRTSWirePositionGrid& Grid,
                                                         FRTSKeyframePackReport* OutReport)
{
	FRTSMovePrediction Result;
	Result.Sequence = Prediction.Sequence;
	Result.Epoch = Prediction.Epoch;
	Result.bIsTeleport = Prediction.bIsTeleport;
	const int32 NumKeyframes = FMath::Clamp(Prediction.NumKeyframes, 0, FRTSMovePrediction::MaxKeyframes);
	for (int32 Index = 0; Index < NumKeyframes; ++Index)
	{
		Result.AddKeyframe(RoundTripKeyframe(Prediction.Keyframes[Index], Grid, OutReport));
	}
	return Result;
}

int32 FRTSKeyframeWire::GetKeyframeBits(const FRTSWirePositionGrid& Grid)
{
	return TimeBits + Grid.GetPositionBits() + YawBits;
}

int32 FRTSKeyframeWire::GetPredictionBits(const FRTSWirePositionGrid& Grid, const int32 NumKeyframes)
{
	return PredictionHeaderBits + FMath::Clamp(NumKeyframes, 0, FRTSMovePrediction::MaxKeyframes) * GetKeyframeBits(Grid);
}

FRTSPackedTimerPrediction FRTSKeyframeWire::PackTimer(const FRTSTimerPrediction& Timer)
{
	FRTSPackedTimerPrediction Packed;
	Packed.StartMilliseconds = PackTime(Timer.GetStartTime());
	Packed.EndMilliseconds = PackTime(Timer.GetEndTime());
	Packed.ProgressAtStart = PackProgress(Timer.GetProgressAtStart());
	Packed.bIsPaused = Timer.GetIsPaused();
	return Packed;
}

FRTSTimerPrediction FRTSKeyframeWire::UnpackTimer(const FRTSPackedTimerPrediction& Packed)
{
	const double StartTime = UnpackTime(Packed.StartMilliseconds);
	const double EndTime = UnpackTime(Packed.EndMilliseconds);
	const float Progress = UnpackProgress(Packed.ProgressAtStart);
	if (Packed.bIsPaused)
	{
		return FRTSTimerPrediction::MakePaused(StartTime, Progress, EndTime - StartTime);
	}
	return FRTSTimerPrediction::MakeRunning(StartTime, EndTime, Progress);
}
