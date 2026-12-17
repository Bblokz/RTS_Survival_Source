// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTSPathAdherencePath.h"
#include "RTSPathAdherenceStats.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

struct FNavPathPoint;

namespace RTSPathAdherence
{
	/** What was read from the game about one unit for one sample. */
	struct FUnitSample
	{
		FVector2D Location = FVector2D::ZeroVector;
		// Height of the location; only written to the motion dump.
		double LocationZ = 0.0;
		// The unit's own velocity; only used when bHasVelocity, else the speed comes from the last two locations.
		FVector2D Velocity = FVector2D::ZeroVector;
		bool bHasVelocity = false;
		float YawDegrees = 0.f;
		bool bHasYaw = false;

		// The points of the path the unit follows; null when it has none or its path follower is not moving along
		// it (a paused move keeps its path). Only read during the call.
		const TArray<FNavPathPoint>* PathPoints = nullptr;
		// Index of the path point at which the segment the unit is on starts: the unit steers at the point after it.
		int32 SegmentIndex = 0;
		// The closest point of the path is searched from this many segments before that one up to the path's end.
		int32 SegmentsSearchedBehind = 1;
		// The path follower holds a move request that is paused or still waits for its path.
		bool bIsPausedOrWaiting = false;
		// Id of the move request the path belongs to; a new path under the same id is a re-plan.
		uint32 MoveRequestId = 0;
		bool bIsPartialPath = false;

		// Degrees per second the unit can turn; 0 when it could not be read.
		float TurnRateDegPerSecond = 0.f;
		// Whether the unit means to drive backwards; only used when bHasReverseIntent, else it is derived from
		// the direction it moves in.
		bool bWantsReverse = false;
		bool bHasReverseIntent = false;
		bool bIsStuck = false;
		// The optimizer ticks the unit's movement less often than the measurement samples it.
		bool bIsTickThrottled = false;
		// The unit is a team weapon (or its crew) that is pushed along a path the measurement cannot read.
		bool bIsPushedGunMove = false;
		// The unit's location is not comparable with the last sample (the soldiers its centre is made of changed).
		bool bIsDiscontinuity = false;
	};

	/** What one sample worked out about a unit; for the trace and the motion dump. */
	struct FSampleResult
	{
		// False when the sample only restarted the unit's track (first sample, teleport, changed squad).
		bool bIsMeasured = false;
		bool bIsMoving = false;
		// Moved at the sample before and not at this one.
		bool bHasStopped = false;
		bool bIsReversing = false;
		bool bHasPath = false;
		bool bHasPathChanged = false;
		float SpeedCmPerSecond = 0.f;
		// The unit's own velocity, or the one of its last two locations when it has none.
		FVector2D Velocity = FVector2D::ZeroVector;
		// Only set when bHasPath.
		FClosestPathPoint Closest;
		float LateralToPursuitLineCm = 0.f;
	};

	/**
	 * @brief The state the measurement keeps for one unit between samples: its last location, a copy of its path,
	 * the progress updates a host would have sent (one simulation per tolerance) and the yaw of a client that
	 * faces along the path. AddSample adds one sample to the sums of the unit's kind.
	 */
	class FUnitTrack
	{
	public:
		/**
		 * @param Sample What was read about the unit now.
		 * @param DeltaSeconds Game seconds since the last sample.
		 * @param NowSeconds Game time of this sample.
		 * @param Stats The sums of the unit's kind.
		 * @param OutResult What the sample worked out.
		 */
		void AddSample(const FUnitSample& Sample, float DeltaSeconds, double NowSeconds, FKindStats& Stats,
		               FSampleResult& OutResult);

		/** @brief The unit could not be sampled (hidden, carried, gone): its next sample starts afresh. */
		void Interrupt();

	private:
		/** One simulated progress update: at time T0 the unit was D0 along its path and moved at V0. */
		struct FProgressPrediction
		{
			bool bIsValid = false;
			float DistanceCm = 0.f;
			float SpeedCmPerSecond = 0.f;
			double TimeSeconds = 0.0;
		};

		/** What one sample works out before it is added to the sums. */
		struct FSampleMotion
		{
			FVector2D Displacement = FVector2D::ZeroVector;
			float SpeedCmPerSecond = 0.f;
			float YawRateDegPerSecond = 0.f;
			bool bIsMoving = false;
			bool bIsReversing = false;
			bool bHasPathChanged = false;
		};

		void RememberSample(const FUnitSample& Sample, const FSampleMotion& Motion);
		/** @return Whether the points of the unit's path differ from those of the last sample. */
		bool UpdatePath(const FUnitSample& Sample, FKindStats& Stats);
		void AddReplacementComparison(const FPathPolyline& NewPath, const FPathPolyline& OldPath, FKindStats& Stats) const;
		void SampleWithoutPath(const FUnitSample& Sample, const FSampleMotion& Motion, float DeltaSeconds,
		                       FKindStats& Stats);
		/** @return Distance to the straight line from where the unit got its current target point to that point. */
		float UpdatePursuitLine(const FUnitSample& Sample, const FSampleMotion& Motion);
		/** @return Whether the unit's yaw is along the path's direction, or against it while it reverses. */
		bool GetIsAlignedWithPath(const FUnitSample& Sample, const FSampleMotion& Motion,
		                          const FClosestPathPoint& Closest) const;
		void SampleOffPath(float LateralCm, float DeltaSeconds, FKindStats& Stats);
		void EndOffPathEpisodes();
		void SampleFacing(const FUnitSample& Sample, const FSampleMotion& Motion, const FClosestPathPoint& Closest,
		                  float DeltaSeconds, FKindStats& Stats);
		void SampleProgress(const FUnitSample& Sample, const FSampleMotion& Motion, const FClosestPathPoint& Closest,
		                    float DeltaSeconds, double NowSeconds, FKindStats& Stats);
		void ForgetPredictions();

		bool bM_HasLastSample = false;
		FVector2D M_LastLocation = FVector2D::ZeroVector;
		float M_LastYawDegrees = 0.f;
		bool bM_HasLastYaw = false;
		bool bM_HasEverMoved = false;
		bool bM_WasMoving = false;
		bool bM_WasReversing = false;
		float M_SecondsBelowMovingSpeed = 0.f;

		// Two copies so a new path can be compared with the one it replaced without allocating.
		FPathPolyline M_Paths[2];
		int32 M_ActivePath = 0;
		bool bM_HasPath = false;
		uint32 M_PathHash = 0;
		uint32 M_MoveRequestId = 0;
		float M_ProgressCm = 0.f;
		// Starts past CoastSeconds: a unit that never had a path does not roll out of one.
		float M_SecondsWithoutPath = CoastSeconds + 1.f;

		// Where the unit was when it got the path point it steers at, and which point that is.
		bool bM_HasPursuitLine = false;
		FVector2D M_PursuitLineStart = FVector2D::ZeroVector;
		int32 M_PursuitTargetIndex = INDEX_NONE;

		FProgressPrediction M_Predictions[NumProgressTolerances];
		// The unit was off its path or without one, so the first sample back on a path needs a progress update.
		bool bM_NeedsProgressUpdate = true;

		bool bM_IsOffPath[NumOffPathLimits] = {};
		float M_OffPathEpisodeSeconds[NumOffPathLimits] = {};

		bool bM_HasSimulatedYaw = false;
		float M_SimulatedYawDegrees[NumYawFollowRates] = {};
	};
}

#endif // RTS_WITH_MAP_TESTS
