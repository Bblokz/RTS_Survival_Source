// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTSPathAdherenceSampler.h"

#if RTS_WITH_MAP_TESTS

#include "AI/Navigation/NavigationTypes.h"

namespace RTSPathAdherencePrivate
{
	// Slower than this a unit stands still.
	constexpr float MovingSpeedCmPerSecond = 10.f;
	// A unit the optimizer ticks every half second does not move between two samples: while it is on a path it
	// only counts as stopped after it stood still this long.
	constexpr float StopConfirmSeconds = 0.55f;
	// Faster than this between two samples is a teleport, not a move (180 km/h).
	constexpr float JumpSpeedCmPerSecond = 5000.f;
	// A unit that moves this much against the way it faces drives backwards.
	constexpr double ReversingDotLimit = -0.3;
	// A standing unit whose yaw changes faster than this turns on the spot.
	constexpr float PivotYawRateDegPerSecond = 5.f;
	constexpr float HalfTurnDegrees = 180.f;
	// A path needs two points to have a direction.
	constexpr int32 MinPathPoints = 2;

	float GetYawOfDirection(const FVector2D& Direction)
	{
		return FMath::RadiansToDegrees(FMath::Atan2(static_cast<float>(Direction.Y), static_cast<float>(Direction.X)));
	}

	float GetAngleBetweenYaws(const float YawA, const float YawB)
	{
		return FMath::Abs(FMath::FindDeltaAngleDegrees(YawA, YawB));
	}
}

namespace RTSPathAdherence
{
	void FUnitTrack::AddSample(const FUnitSample& Sample, const float DeltaSeconds, const double NowSeconds,
	                           FKindStats& Stats, FSampleResult& OutResult)
	{
		using namespace RTSPathAdherencePrivate;
		OutResult = FSampleResult();
		FSampleMotion Motion;
		if (Sample.bIsDiscontinuity || not bM_HasLastSample || DeltaSeconds <= 0.f)
		{
			Interrupt();
			RememberSample(Sample, Motion);
			return;
		}
		Motion.Displacement = Sample.Location - M_LastLocation;
		Motion.SpeedCmPerSecond = static_cast<float>(Motion.Displacement.Size()) / DeltaSeconds;
		if (Motion.SpeedCmPerSecond > JumpSpeedCmPerSecond)
		{
			++Stats.Jumps;
			Interrupt();
			RememberSample(Sample, Motion);
			return;
		}
		const bool bMovedNow = Motion.SpeedCmPerSecond > MovingSpeedCmPerSecond;
		M_SecondsBelowMovingSpeed = bMovedNow ? 0.f : M_SecondsBelowMovingSpeed + DeltaSeconds;
		const bool bIsBetweenSlowTicks = Sample.bIsTickThrottled && Sample.PathPoints != nullptr && bM_WasMoving
			&& M_SecondsBelowMovingSpeed < StopConfirmSeconds;
		Motion.bIsMoving = bMovedNow || bIsBetweenSlowTicks;
		if (Sample.bHasYaw && bM_HasLastYaw)
		{
			Motion.YawRateDegPerSecond = GetAngleBetweenYaws(Sample.YawDegrees, M_LastYawDegrees) / DeltaSeconds;
		}
		if (Sample.bHasReverseIntent)
		{
			Motion.bIsReversing = Sample.bWantsReverse;
		}
		else if (bMovedNow && Sample.bHasYaw)
		{
			const float YawRadians = FMath::DegreesToRadians(Sample.YawDegrees);
			const FVector2D Forward(FMath::Cos(YawRadians), FMath::Sin(YawRadians));
			Motion.bIsReversing =
				FVector2D::DotProduct(Motion.Displacement.GetSafeNormal(), Forward) < ReversingDotLimit;
		}
		else
		{
			// Between two steps of a unit that is ticked slowly the direction it moves in is unknown.
			Motion.bIsReversing = bM_WasReversing && Motion.bIsMoving;
		}
		Motion.bHasPathChanged = UpdatePath(Sample, Stats);
		OutResult.bIsMeasured = true;
		OutResult.bIsMoving = Motion.bIsMoving;
		OutResult.bHasStopped = bM_WasMoving && not Motion.bIsMoving;
		OutResult.bIsReversing = Motion.bIsReversing;
		OutResult.bHasPathChanged = Motion.bHasPathChanged;
		OutResult.SpeedCmPerSecond = Motion.SpeedCmPerSecond;
		OutResult.Velocity = Sample.bHasVelocity ? Sample.Velocity : Motion.Displacement / DeltaSeconds;

		if (Motion.bIsMoving)
		{
			Stats.MovingSeconds += DeltaSeconds;
			Stats.UnitsThatMoved += bM_HasEverMoved ? 0 : 1;
			bM_HasEverMoved = true;
			Stats.TickThrottledMovingSeconds += Sample.bIsTickThrottled ? DeltaSeconds : 0.f;
		}
		Stats.StuckSeconds += Sample.bIsStuck ? DeltaSeconds : 0.f;

		FClosestPathPoint Closest;
		const bool bIsNearPath = bM_HasPath && M_Paths[M_ActivePath].FindClosestPoint(
			Sample.Location, Sample.SegmentIndex - Sample.SegmentsSearchedBehind, Closest);
		if (not bIsNearPath)
		{
			SampleWithoutPath(Sample, Motion, DeltaSeconds, Stats);
			RememberSample(Sample, Motion);
			return;
		}

		M_SecondsWithoutPath = 0.f;
		M_ProgressCm = Closest.DistanceAlongCm;
		const float LateralToPursuitLineCm = UpdatePursuitLine(Sample, Motion);
		OutResult.bHasPath = true;
		OutResult.Closest = Closest;
		OutResult.LateralToPursuitLineCm = LateralToPursuitLineCm;
		if (Motion.bIsMoving)
		{
			Stats.MovingWithPathSeconds += DeltaSeconds;
			Stats.LateralCm.Add(Closest.LateralCm, DeltaSeconds);
			Stats.LateralToPursuitLineCm.Add(LateralToPursuitLineCm, DeltaSeconds);
			Stats.ClosestAheadSeconds += Closest.SegmentIndex > Sample.SegmentIndex ? DeltaSeconds : 0.f;
			if (GetIsAlignedWithPath(Sample, Motion, Closest))
			{
				Stats.AlignedSeconds += DeltaSeconds;
				Stats.LateralAlignedCm.Add(Closest.LateralCm, DeltaSeconds);
			}
			SampleOffPath(Closest.LateralCm, DeltaSeconds, Stats);
		}
		else
		{
			EndOffPathEpisodes();
		}
		SampleFacing(Sample, Motion, Closest, DeltaSeconds, Stats);
		SampleProgress(Sample, Motion, Closest, DeltaSeconds, NowSeconds, Stats);
		RememberSample(Sample, Motion);
	}

	void FUnitTrack::Interrupt()
	{
		bM_HasLastSample = false;
		bM_HasLastYaw = false;
		bM_WasMoving = false;
		bM_WasReversing = false;
		M_SecondsBelowMovingSpeed = 0.f;
		bM_HasSimulatedYaw = false;
		bM_HasPursuitLine = false;
		EndOffPathEpisodes();
		ForgetPredictions();
	}

	void FUnitTrack::SampleWithoutPath(const FUnitSample& Sample, const FSampleMotion& Motion,
	                                   const float DeltaSeconds, FKindStats& Stats)
	{
		EndOffPathEpisodes();
		ForgetPredictions();
		bM_HasSimulatedYaw = false;
		bM_HasPursuitLine = false;
		const bool bIsCoasting = M_SecondsWithoutPath < CoastSeconds;
		M_SecondsWithoutPath = FMath::Min(M_SecondsWithoutPath + DeltaSeconds, CoastSeconds + 1.f);
		if (not Motion.bIsMoving)
		{
			return;
		}
		Stats.NoPathMovingSeconds += DeltaSeconds;
		Stats.NoPathPushedGunSeconds += Sample.bIsPushedGunMove ? DeltaSeconds : 0.f;
		Stats.NoPathPausedOrWaitingSeconds += Sample.bIsPausedOrWaiting ? DeltaSeconds : 0.f;
		Stats.NoPathCoastingSeconds += bIsCoasting ? DeltaSeconds : 0.f;
	}

	float FUnitTrack::UpdatePursuitLine(const FUnitSample& Sample, const FSampleMotion& Motion)
	{
		const FPathPolyline& Path = M_Paths[M_ActivePath];
		const int32 TargetIndex = FMath::Clamp(Sample.SegmentIndex + 1, 0, Path.Num() - 1);
		if (not bM_HasPursuitLine || Motion.bHasPathChanged || TargetIndex != M_PursuitTargetIndex)
		{
			// The target point was new some time since the last sample: the unit was still where it was then.
			bM_HasPursuitLine = true;
			M_PursuitLineStart = M_LastLocation;
			M_PursuitTargetIndex = TargetIndex;
		}
		return FPathPolyline::GetDistanceToSegment(Sample.Location, M_PursuitLineStart, Path.GetPoint(TargetIndex));
	}

	bool FUnitTrack::GetIsAlignedWithPath(const FUnitSample& Sample, const FSampleMotion& Motion,
	                                      const FClosestPathPoint& Closest) const
	{
		using namespace RTSPathAdherencePrivate;
		if (not Sample.bHasYaw || not Closest.bHasTangent)
		{
			return false;
		}
		const float TangentYaw = GetYawOfDirection(Closest.Tangent);
		const float WantedYaw = Motion.bIsReversing ? TangentYaw + HalfTurnDegrees : TangentYaw;
		return GetAngleBetweenYaws(Sample.YawDegrees, WantedYaw) <= AlignedYawLimitDeg;
	}

	void FUnitTrack::RememberSample(const FUnitSample& Sample, const FSampleMotion& Motion)
	{
		bM_HasLastSample = true;
		M_LastLocation = Sample.Location;
		M_LastYawDegrees = Sample.YawDegrees;
		bM_HasLastYaw = Sample.bHasYaw;
		bM_WasMoving = Motion.bIsMoving;
		bM_WasReversing = Motion.bIsReversing;
	}

	bool FUnitTrack::UpdatePath(const FUnitSample& Sample, FKindStats& Stats)
	{
		using namespace RTSPathAdherencePrivate;
		if (Sample.PathPoints == nullptr || Sample.PathPoints->Num() < MinPathPoints)
		{
			bM_HasPath = false;
			return false;
		}
		const TArray<FNavPathPoint>& PathPoints = *Sample.PathPoints;
		const uint32 NewHash = FPathPolyline::HashPathPoints(PathPoints);
		const bool bIsSamePath = bM_HasPath && NewHash == M_PathHash;
		const bool bIsSameRequest = Sample.MoveRequestId == M_MoveRequestId;
		M_MoveRequestId = Sample.MoveRequestId;
		if (bIsSamePath)
		{
			return false;
		}

		const int32 OldPath = M_ActivePath;
		const int32 NewPath = 1 - M_ActivePath;
		M_Paths[NewPath].Assign(PathPoints);
		++Stats.PathChanges;
		Stats.PartialPaths += Sample.bIsPartialPath ? 1 : 0;
		Stats.PathPoints += PathPoints.Num();
		Stats.MostPathPoints = FMath::Max(Stats.MostPathPoints, PathPoints.Num());
		Stats.PathLengthCm += M_Paths[NewPath].GetLengthCm();
		Stats.PathBytes += PathMessageHeaderBytes + PathPointBytes * PathPoints.Num();
		if (bM_HasPath)
		{
			++Stats.PathReplacements;
			Stats.InPlaceReplans += bIsSameRequest ? 1 : 0;
			AddReplacementComparison(M_Paths[NewPath], M_Paths[OldPath], Stats);
		}
		M_ActivePath = NewPath;
		M_PathHash = NewHash;
		bM_HasPath = true;
		return true;
	}

	void FUnitTrack::AddReplacementComparison(const FPathPolyline& NewPath, const FPathPolyline& OldPath,
	                                          FKindStats& Stats) const
	{
		int32 PointsCompared = 0;
		int32 PointsShared = 0;
		const bool bHasSameGoal = NewPath.CompareWithRemainderOf(OldPath, M_ProgressCm, PointsCompared, PointsShared);
		Stats.ReplacementPointsCompared += PointsCompared;
		Stats.ReplacementPointsShared += PointsShared;
		Stats.ReplacementsWithSameGoal += bHasSameGoal ? 1 : 0;
	}

	void FUnitTrack::SampleOffPath(const float LateralCm, const float DeltaSeconds, FKindStats& Stats)
	{
		for (int32 LimitIndex = 0; LimitIndex < NumOffPathLimits; ++LimitIndex)
		{
			if (LateralCm <= OffPathLimitsCm[LimitIndex])
			{
				bM_IsOffPath[LimitIndex] = false;
				continue;
			}
			if (not bM_IsOffPath[LimitIndex])
			{
				bM_IsOffPath[LimitIndex] = true;
				M_OffPathEpisodeSeconds[LimitIndex] = 0.f;
				++Stats.OffPathEpisodes[LimitIndex];
			}
			M_OffPathEpisodeSeconds[LimitIndex] += DeltaSeconds;
			Stats.OffPathSeconds[LimitIndex] += DeltaSeconds;
			Stats.LongestOffPathEpisodeSeconds[LimitIndex] = FMath::Max(
				Stats.LongestOffPathEpisodeSeconds[LimitIndex],
				static_cast<double>(M_OffPathEpisodeSeconds[LimitIndex]));
		}
	}

	void FUnitTrack::EndOffPathEpisodes()
	{
		for (bool& bIsOffPath : bM_IsOffPath)
		{
			bIsOffPath = false;
		}
	}

	void FUnitTrack::SampleFacing(const FUnitSample& Sample, const FSampleMotion& Motion,
	                              const FClosestPathPoint& Closest, const float DeltaSeconds, FKindStats& Stats)
	{
		using namespace RTSPathAdherencePrivate;
		if (not Sample.bHasYaw || not Closest.bHasTangent)
		{
			bM_HasSimulatedYaw = false;
			return;
		}
		// Every path message carries the yaw the unit has when it is sent.
		bM_HasSimulatedYaw = bM_HasSimulatedYaw && not Motion.bHasPathChanged;
		const float TangentYaw = GetYawOfDirection(Closest.Tangent);
		// The client turns towards the path's direction (its rear when the unit reverses) at a fixed rate.
		const float WantedYaw = Motion.bIsReversing ? TangentYaw + HalfTurnDegrees : TangentYaw;
		const bool bIsPivoting = not Motion.bIsMoving && Motion.YawRateDegPerSecond > PivotYawRateDegPerSecond;
		if (Motion.bIsMoving)
		{
			Stats.YawVersusTangentDeg.Add(GetAngleBetweenYaws(Sample.YawDegrees, WantedYaw), DeltaSeconds);
			Stats.ReversingSeconds += Motion.bIsReversing ? DeltaSeconds : 0.f;
		}
		Stats.PivotingSeconds += bIsPivoting ? DeltaSeconds : 0.f;

		for (int32 RateIndex = 0; RateIndex < NumYawFollowRates; ++RateIndex)
		{
			float TurnRate = YawFollowFixedRatesDegPerSecond[RateIndex];
			if (RateIndex == 0)
			{
				TurnRate = Sample.TurnRateDegPerSecond > 0.f
					           ? Sample.TurnRateDegPerSecond
					           : YawFollowDefaultRateDegPerSecond;
			}
			float& SimulatedYaw = M_SimulatedYawDegrees[RateIndex];
			if (not bM_HasSimulatedYaw)
			{
				SimulatedYaw = Sample.YawDegrees;
			}
			const float MaxStep = TurnRate * DeltaSeconds;
			const float Step = FMath::Clamp(FMath::FindDeltaAngleDegrees(SimulatedYaw, WantedYaw), -MaxStep, MaxStep);
			SimulatedYaw = FMath::UnwindDegrees(SimulatedYaw + Step);
			if (Motion.bIsMoving || bIsPivoting)
			{
				Stats.YawFollowErrorDeg[RateIndex].Add(GetAngleBetweenYaws(Sample.YawDegrees, SimulatedYaw),
				                                       DeltaSeconds);
			}
		}
		bM_HasSimulatedYaw = true;
	}

	void FUnitTrack::SampleProgress(const FUnitSample& Sample, const FSampleMotion& Motion,
	                                const FClosestPathPoint& Closest, const float DeltaSeconds,
	                                const double NowSeconds, FKindStats& Stats)
	{
		if (Closest.LateralCm > OffPathLimitsCm[FallbackOffPathLimitIndex])
		{
			// Sent as keyframes until it is back on its path.
			ForgetPredictions();
			return;
		}
		const bool bMustUpdate = bM_NeedsProgressUpdate || Motion.bHasPathChanged
			|| Motion.bIsMoving != bM_WasMoving || Motion.bIsReversing != bM_WasReversing;
		float SpeedAlongPath = 0.f;
		if (Motion.bIsMoving && Closest.bHasTangent)
		{
			const FVector2D Velocity = Sample.bHasVelocity ? Sample.Velocity : Motion.Displacement / DeltaSeconds;
			SpeedAlongPath = static_cast<float>(FVector2D::DotProduct(Velocity, Closest.Tangent));
		}
		const float PathLengthCm = M_Paths[M_ActivePath].GetLengthCm();
		for (int32 ToleranceIndex = 0; ToleranceIndex < NumProgressTolerances; ++ToleranceIndex)
		{
			FProgressPrediction& Prediction = M_Predictions[ToleranceIndex];
			const float SecondsSinceUpdate = static_cast<float>(NowSeconds - Prediction.TimeSeconds);
			const float PredictedCm = FMath::Clamp(
				Prediction.DistanceCm + Prediction.SpeedCmPerSecond * SecondsSinceUpdate, 0.f, PathLengthCm);
			const bool bIsOutOfTolerance =
				FMath::Abs(Closest.DistanceAlongCm - PredictedCm) > ProgressTolerancesCm[ToleranceIndex];
			if (not bMustUpdate && Prediction.bIsValid && not bIsOutOfTolerance)
			{
				continue;
			}
			++Stats.ProgressUpdates[ToleranceIndex];
			Prediction.bIsValid = true;
			Prediction.DistanceCm = Closest.DistanceAlongCm;
			Prediction.SpeedCmPerSecond = SpeedAlongPath;
			Prediction.TimeSeconds = NowSeconds;
		}
		bM_NeedsProgressUpdate = false;
	}

	void FUnitTrack::ForgetPredictions()
	{
		bM_NeedsProgressUpdate = true;
		for (FProgressPrediction& Prediction : M_Predictions)
		{
			Prediction.bIsValid = false;
		}
	}
}

#endif // RTS_WITH_MAP_TESTS
