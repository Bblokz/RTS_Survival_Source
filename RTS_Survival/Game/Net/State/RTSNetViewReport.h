// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Game/Players/RTSPlayerViewsSubsystem.h"

/**
 * @brief What a client tells the host about its camera: where it stands, where it looks and how wide.
 * The host uses it for one thing: units a client looks at are not throttled (URTSOptimizer), so the client
 * is not shown the steps of a unit that only the host's own camera does not see.
 */
struct FRTSNetViewReport
{
	FVector Location = FVector::ZeroVector;
	float YawDegrees = 0.f;
	float PitchDegrees = 0.f;
	// The camera's whole horizontal field of view.
	float FovDegrees = 0.f;
};

/**
 * @brief Pure. The rules of the view report on both sides: when the client sends one, when the host takes one,
 * what the host makes of it, and the view test the optimizer runs.
 * A client can only ask the host to spend what the game's camera could cost: the view it claims must lie inside
 * the world box, is cut to the widest angle, the greatest height above the ground and the flattest tilt the
 * rule allows, and is taken at most once per MinAcceptIntervalSeconds.
 */
struct FRTSNetViewRule
{
	// The client sends its view this often while its camera stands, and sooner after a large move or turn.
	static constexpr double SendIntervalSeconds = 0.25;
	static constexpr double MinSendIntervalSeconds = 0.1;
	static constexpr double LargeMoveCm = 500.0;
	static constexpr float LargeTurnDegrees = 5.f;
	// The host takes no report sooner than this after the last one it took: 12 a second at most.
	static constexpr double MinAcceptIntervalSeconds = 0.08;
	// A view the host got no report for in this long is dropped: the client stopped telling.
	static constexpr double StaleSeconds = 3.0;
	// The widest and narrowest view a report can claim. The game's camera shows 90 degrees; a wider claim
	// would have the host un-throttle units the client cannot see.
	static constexpr float MaxFovDegrees = 100.f;
	static constexpr float MinFovDegrees = 5.f;
	// The camera hangs at most this high above the ground under it: the game's camera arm at its longest
	// (4800 cm, RTSCameraDeveloperSettings) and room for the ground it follows. A higher claim is lowered.
	static constexpr double MaxHeightAboveGroundCm = 6000.0;
	// The upper edge of the view stays this far below the horizon, so the ground a view covers has an end.
	// The game's camera at its flattest tilt (52 degrees down) with its 90 degree view is 7 degrees below it.
	static constexpr float MinDegreesBelowHorizon = 5.f;
	static constexpr float StraightDownDegrees = -90.f;
	// The angles of a report travel as 16 bits a turn.
	static constexpr float AngleStepsPerDegree = 65536.f / 360.f;

	static int16 PackAngle(const float Degrees)
	{
		const int32 Steps = FMath::RoundToInt32(FRotator3f::NormalizeAxis(Degrees) * AngleStepsPerDegree);
		return static_cast<int16>(FMath::Clamp(Steps, static_cast<int32>(MIN_int16), static_cast<int32>(MAX_int16)));
	}

	static float UnpackAngle(const int16 Packed)
	{
		return static_cast<float>(Packed) / AngleStepsPerDegree;
	}

	static uint8 PackFov(const float FovDegrees)
	{
		return static_cast<uint8>(FMath::Clamp(FMath::RoundToInt32(FovDegrees), 0, static_cast<int32>(MAX_uint8)));
	}

	/** @return Whether the client sends its view now. */
	static bool GetIsSendDue(const FRTSNetViewReport& Now, const FRTSNetViewReport& LastSent, const bool bHasSent,
	                         const double SecondsSinceSent)
	{
		if (not bHasSent || SecondsSinceSent >= SendIntervalSeconds)
		{
			return true;
		}
		const bool bHasChangedMuch = FVector::DistSquared(Now.Location, LastSent.Location) > FMath::Square(LargeMoveCm)
			|| FMath::Abs(FRotator3f::NormalizeAxis(Now.YawDegrees - LastSent.YawDegrees)) > LargeTurnDegrees
			|| FMath::Abs(FRotator3f::NormalizeAxis(Now.PitchDegrees - LastSent.PitchDegrees)) > LargeTurnDegrees;
		return bHasChangedMuch && SecondsSinceSent >= MinSendIntervalSeconds;
	}

	/** @return Whether the host takes a report now; one that comes too soon after the last is dropped unread. */
	static bool GetIsAcceptDue(const bool bHasAccepted, const double SecondsSinceAccepted)
	{
		return not bHasAccepted || SecondsSinceAccepted >= MinAcceptIntervalSeconds;
	}

	/** @return Whether the host may read the report at all: every number is one, and the camera is in the world box. */
	static bool GetIsReportUsable(const FRTSNetViewReport& Report, const FVector& BoxMin, const FVector& BoxMax)
	{
		const bool bIsFinite = not Report.Location.ContainsNaN() && FMath::IsFinite(Report.YawDegrees)
			&& FMath::IsFinite(Report.PitchDegrees) && FMath::IsFinite(Report.FovDegrees);
		return bIsFinite && FBox(BoxMin, BoxMax).IsInsideOrOn(Report.Location);
	}

	/**
	 * @brief Cuts a report to what the game's camera can show: the field of view to its range, the height to
	 * MaxHeightAboveGroundCm above the ground, the tilt so that the view's upper edge stays below the horizon.
	 * The ground the cut view covers then ends at most MaxHeightAboveGroundCm / tan(MinDegreesBelowHorizon) away.
	 * @param GroundZ Height of the ground under the camera.
	 */
	static FRTSNetViewReport ClampToGameCamera(const FRTSNetViewReport& Report, const double GroundZ)
	{
		FRTSNetViewReport Clamped = Report;
		Clamped.FovDegrees = FMath::Clamp(Report.FovDegrees, MinFovDegrees, MaxFovDegrees);
		Clamped.Location.Z = FMath::Min(Report.Location.Z, GroundZ + MaxHeightAboveGroundCm);
		const float FlattestPitchDegrees = -(Clamped.FovDegrees * 0.5f + MinDegreesBelowHorizon);
		Clamped.PitchDegrees = FMath::Clamp(FRotator3f::NormalizeAxis(Report.PitchDegrees), StraightDownDegrees,
		                                    FlattestPitchDegrees);
		return Clamped;
	}

	/**
	 * @brief Host: makes the view the optimizer tests against from what a client sent.
	 * @param BoxMin BoxMax The world box; a camera outside it is refused.
	 * @param GroundZ Height of the ground under the reported camera.
	 * @param OutUsedReport The report as it was used: cut to what the game's camera can show.
	 * @return False for a report that is refused: a number that is none, or a place outside the box. A view
	 * that is too wide, too high or too flat is not refused: it is cut.
	 */
	static bool TryMakeView(const FRTSNetViewReport& Report, const FVector& BoxMin, const FVector& BoxMax,
	                        const double GroundZ, FRTSNetViewReport& OutUsedReport, FRTSPlayerView& OutView)
	{
		if (not GetIsReportUsable(Report, BoxMin, BoxMax))
		{
			return false;
		}
		OutUsedReport = ClampToGameCamera(Report, GroundZ);
		OutView.Location = OutUsedReport.Location;
		OutView.Forward = FRotator(OutUsedReport.PitchDegrees, OutUsedReport.YawDegrees, 0.0).Vector();
		OutView.CosHalfFov = FMath::Cos(FMath::DegreesToRadians(OutUsedReport.FovDegrees * 0.5f));
		return true;
	}

	/** @return Whether the place lies in the view's cone: the test URTSOptimizer runs per view. */
	static bool GetIsInView(const FRTSPlayerView& View, const FVector& Location)
	{
		const FVector ToLocation = (Location - View.Location).GetSafeNormal();
		return FVector::DotProduct(View.Forward, ToLocation) >= View.CosHalfFov;
	}
};
