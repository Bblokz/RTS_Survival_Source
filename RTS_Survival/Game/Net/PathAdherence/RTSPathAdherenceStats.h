// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

namespace RTSPathAdherence
{
	/** The groups the measurement reports on; every measured unit belongs to exactly one. */
	enum class EUnitKind : uint8
	{
		TrackedVehicle,
		// Wheeled vehicles, base trucks (nomadic vehicles) and harvesters.
		WheeledVehicle,
		// One soldier of an infantry squad.
		Soldier,
		// The mean location of the soldiers of one infantry squad, against the path of the squad's first soldier.
		SquadCentre,
		// One soldier of a team weapon crew.
		TeamWeaponCrew,
		// The gun of a team weapon, against the path of its crew's first soldier.
		TeamWeaponGun,
		Count
	};

	inline constexpr int32 NumUnitKinds = static_cast<int32>(EUnitKind::Count);

	// Progress tolerances that are simulated side by side: the host would send a progress update when the unit is
	// further than this from where the last update predicts it.
	inline constexpr int32 NumProgressTolerances = 3;
	inline constexpr float ProgressTolerancesCm[NumProgressTolerances] = {25.f, 50.f, 100.f};

	// Distances from the path that are counted as "off the path".
	inline constexpr int32 NumOffPathLimits = 3;
	inline constexpr float OffPathLimitsCm[NumOffPathLimits] = {30.f, 60.f, 120.f};
	// The limit past which a unit is taken to be sent as keyframes instead of as progress on its path.
	inline constexpr int32 FallbackOffPathLimitIndex = 1;

	// Turn rates of the simulated client that faces along the path: the unit's own rate (YawFollowDefaultRate when
	// it cannot be read) and two fixed ones.
	inline constexpr int32 NumYawFollowRates = 3;
	inline constexpr float YawFollowFixedRatesDegPerSecond[NumYawFollowRates] = {0.f, 60.f, 120.f};
	inline constexpr float YawFollowDefaultRateDegPerSecond = 120.f;

	// Sizes the byte estimates are made with; none of these messages exists yet.
	// Path message: unit id 2, path id 1, point count 1, host time 4, start yaw 2.
	inline constexpr int32 PathMessageHeaderBytes = 10;
	// One path point: X and Y in 2 cm steps, 24 bits each (reaches 335 km); no Z, the client drops it on the ground.
	inline constexpr int32 PathPointBytes = 6;
	// Progress update: path id, host time, distance along the path, speed and a reverse flag.
	inline constexpr int32 ProgressUpdateBytes = 5;
	// One keyframe: time 32 bits, position 48 bits, yaw 16 bits
	// (Docs/Multiplayer/PredictedKeyframes_Timeline_HostClock_Multiplayer.md).
	inline constexpr int32 KeyframeBytes = 12;
	// One keyframe every sample: the naive rate, not what the keyframe send rule would send. It prices the time a
	// unit is off its path and is the "naive_keyframe_every_tick" figure of the log lines.
	inline constexpr int32 KeyframesPerSecond = 10;

	// A unit whose yaw is within this of the direction of its path (of the opposite direction when it reverses)
	// drives along the path: the turn at the start of a leg is over.
	inline constexpr float AlignedYawLimitDeg = 15.f;
	// A unit that moves without a path this soon after it had one is taken to roll out of its last move.
	inline constexpr float CoastSeconds = 2.f;

	/**
	 * @brief Weighted histogram with a fixed number of bins; values past the last bin are kept in one extra bin,
	 * whose share GetOverflowShare reports. A percentile that falls in that bin is returned as GetLimit.
	 */
	class FHistogram
	{
	public:
		explicit FHistogram(float InBinWidth = 1.f);

		void Add(float Value, float Weight);
		void Merge(const FHistogram& Other);
		/**
		 * @return The upper edge of the bin in which this fraction (0..1) of the weight is reached; 0 when empty.
		 * GetLimit when it is reached past the last bin: the value is then only known to be at least that.
		 */
		float GetPercentile(float Fraction) const;
		float GetMax() const { return M_Max; }
		double GetTotalWeight() const { return M_TotalWeight; }
		/** @return The value from which on values are only counted, not sorted into a bin. */
		float GetLimit() const { return static_cast<float>(NumBins) * M_BinWidth; }
		/** @return Share (0..1) of the weight that lies at or past GetLimit. */
		double GetOverflowShare() const { return M_TotalWeight > 0.0 ? M_Bins[NumBins] / M_TotalWeight : 0.0; }

	private:
		static constexpr int32 NumBins = 1024;

		float M_BinWidth = 1.f;
		float M_Max = 0.f;
		double M_TotalWeight = 0.0;
		// The last bin holds everything past NumBins * M_BinWidth.
		double M_Bins[NumBins + 1] = {};
	};

	/** @brief Everything that is summed up for one kind of unit; seconds are unit-seconds of game time. */
	struct FKindStats
	{
		FKindStats();

		void Merge(const FKindStats& Other);
		/** @return Share of the moving time that would be sent as keyframes: off the path or moving without one. */
		double GetFallbackShare() const;
		/**
		 * @param ToleranceIndex Index into ProgressTolerancesCm.
		 * @return Estimated bytes per second of one moving unit with path plus progress, keyframe fallback included.
		 */
		double GetPathPlusProgressBytesPerSecond(int32 ToleranceIndex) const;

		int32 UnitsThatMoved = 0;
		double MovingSeconds = 0.0;
		double MovingWithPathSeconds = 0.0;
		double NoPathMovingSeconds = 0.0;
		// Part of NoPathMovingSeconds: a team weapon that is pushed along a path the measurement cannot read.
		double NoPathPushedGunSeconds = 0.0;
		// Part of NoPathMovingSeconds: the path follower held a move request that was paused or still waited for
		// its path.
		double NoPathPausedOrWaitingSeconds = 0.0;
		// Part of NoPathMovingSeconds: within CoastSeconds after the unit last had a path.
		double NoPathCoastingSeconds = 0.0;
		// Part of MovingWithPathSeconds: the unit's yaw was within AlignedYawLimitDeg of the path's direction.
		double AlignedSeconds = 0.0;
		// Part of MovingWithPathSeconds: the closest point lay on a later segment than the one the path follower
		// is on. On a path that doubles back this can be a later lap, which makes the lateral distance too small.
		double ClosestAheadSeconds = 0.0;
		double OffPathSeconds[NumOffPathLimits] = {};
		int32 OffPathEpisodes[NumOffPathLimits] = {};
		double LongestOffPathEpisodeSeconds[NumOffPathLimits] = {};
		int64 ProgressUpdates[NumProgressTolerances] = {};

		// Every time the points of a unit's path differ from those of the sample before, a first path included.
		int32 PathChanges = 0;
		// Part of PathChanges: the unit already had a path.
		int32 PathReplacements = 0;
		// Part of PathReplacements: the move request stayed the same, so the path was re-planned under the unit.
		int32 InPlaceReplans = 0;
		int32 PartialPaths = 0;
		int32 MostPathPoints = 0;
		int64 PathPoints = 0;
		double PathLengthCm = 0.0;
		int64 PathBytes = 0;
		// Points of replacement paths (without their first) and how many of them lie on the rest of the old path.
		int64 ReplacementPointsCompared = 0;
		int64 ReplacementPointsShared = 0;
		int32 ReplacementsWithSameGoal = 0;

		double ReversingSeconds = 0.0;
		// Turning on the spot with a path: slower than the moving speed, yaw changing.
		double PivotingSeconds = 0.0;
		// Time the path follower of a vehicle reported itself stuck, moving or not.
		double StuckSeconds = 0.0;
		// Part of MovingSeconds: the optimizer ticked the unit's movement less often than it was sampled, so its
		// location came in steps and its progress numbers are worse than those of a unit in view.
		double TickThrottledMovingSeconds = 0.0;
		// Samples in which a unit was further from its last location than any unit can drive: teleports.
		int32 Jumps = 0;

		// Distance to the closest point of the part of the path the unit has not left behind.
		FHistogram LateralCm;
		// The same distance, only of the samples counted in AlignedSeconds.
		FHistogram LateralAlignedCm;
		// Distance to the straight line from where the unit was when it got its current target point to that
		// point: small when the unit drives straight at the next path point instead of along the segment.
		FHistogram LateralToPursuitLineCm;
		// Against the opposite of the path's direction while the unit reverses.
		FHistogram YawVersusTangentDeg;
		FHistogram YawFollowErrorDeg[NumYawFollowRates];
	};

	const TCHAR* GetKindName(EUnitKind Kind);

	/**
	 * @brief The line "RTS_PATH_ADHERENCE kind=..." with the numbers the owner asked for.
	 * @param KindName Name of the kind, or "overall".
	 * @param Stats The sums of that kind.
	 * @param bIsFinal Whether this is the line of the end of the run.
	 * @param ElapsedSeconds Game seconds since the measurement started.
	 */
	FString FormatKindLine(const TCHAR* KindName, const FKindStats& Stats, bool bIsFinal, double ElapsedSeconds);

	/** @brief The line "RTS_PATH_ADHERENCE DETAIL kind=..." with the numbers that explain the first line. */
	FString FormatDetailLine(const TCHAR* KindName, const FKindStats& Stats, bool bIsFinal, double ElapsedSeconds);
}

#endif // RTS_WITH_MAP_TESTS
