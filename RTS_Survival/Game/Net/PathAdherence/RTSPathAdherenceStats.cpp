// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTSPathAdherenceStats.h"

#if RTS_WITH_MAP_TESTS

namespace RTSPathAdherencePrivate
{
	constexpr float LateralBinWidthCm = 2.f;
	constexpr float AngleBinWidthDeg = 1.f;
	constexpr double PercentFactor = 100.0;

	double SafeDivide(const double Numerator, const double Denominator)
	{
		return Denominator > 0.0 ? Numerator / Denominator : 0.0;
	}
}

namespace RTSPathAdherence
{
	FHistogram::FHistogram(const float InBinWidth)
		: M_BinWidth(FMath::Max(InBinWidth, KINDA_SMALL_NUMBER))
	{
	}

	void FHistogram::Add(const float Value, const float Weight)
	{
		const float ClampedValue = FMath::Max(Value, 0.f);
		const int32 BinIndex = FMath::Min(FMath::FloorToInt32(ClampedValue / M_BinWidth), NumBins);
		M_Bins[BinIndex] += Weight;
		M_TotalWeight += Weight;
		M_Max = FMath::Max(M_Max, ClampedValue);
	}

	void FHistogram::Merge(const FHistogram& Other)
	{
		for (int32 BinIndex = 0; BinIndex <= NumBins; ++BinIndex)
		{
			M_Bins[BinIndex] += Other.M_Bins[BinIndex];
		}
		M_TotalWeight += Other.M_TotalWeight;
		M_Max = FMath::Max(M_Max, Other.M_Max);
	}

	float FHistogram::GetPercentile(const float Fraction) const
	{
		if (M_TotalWeight <= 0.0)
		{
			return 0.f;
		}
		const double WantedWeight = M_TotalWeight * FMath::Clamp(Fraction, 0.f, 1.f);
		double SummedWeight = 0.0;
		for (int32 BinIndex = 0; BinIndex < NumBins; ++BinIndex)
		{
			SummedWeight += M_Bins[BinIndex];
			if (SummedWeight >= WantedWeight)
			{
				return FMath::Min(static_cast<float>(BinIndex + 1) * M_BinWidth, M_Max);
			}
		}
		// Past the last bin the values are not sorted: only that they are at least the limit is known.
		return GetLimit();
	}

	FKindStats::FKindStats()
		: LateralCm(RTSPathAdherencePrivate::LateralBinWidthCm)
		  , LateralAlignedCm(RTSPathAdherencePrivate::LateralBinWidthCm)
		  , LateralToPursuitLineCm(RTSPathAdherencePrivate::LateralBinWidthCm)
		  , YawVersusTangentDeg(RTSPathAdherencePrivate::AngleBinWidthDeg)
	{
		for (FHistogram& Histogram : YawFollowErrorDeg)
		{
			Histogram = FHistogram(RTSPathAdherencePrivate::AngleBinWidthDeg);
		}
	}

	void FKindStats::Merge(const FKindStats& Other)
	{
		UnitsThatMoved += Other.UnitsThatMoved;
		MovingSeconds += Other.MovingSeconds;
		MovingWithPathSeconds += Other.MovingWithPathSeconds;
		NoPathMovingSeconds += Other.NoPathMovingSeconds;
		NoPathPushedGunSeconds += Other.NoPathPushedGunSeconds;
		NoPathPausedOrWaitingSeconds += Other.NoPathPausedOrWaitingSeconds;
		NoPathCoastingSeconds += Other.NoPathCoastingSeconds;
		AlignedSeconds += Other.AlignedSeconds;
		ClosestAheadSeconds += Other.ClosestAheadSeconds;
		for (int32 LimitIndex = 0; LimitIndex < NumOffPathLimits; ++LimitIndex)
		{
			OffPathSeconds[LimitIndex] += Other.OffPathSeconds[LimitIndex];
			OffPathEpisodes[LimitIndex] += Other.OffPathEpisodes[LimitIndex];
			LongestOffPathEpisodeSeconds[LimitIndex] = FMath::Max(
				LongestOffPathEpisodeSeconds[LimitIndex], Other.LongestOffPathEpisodeSeconds[LimitIndex]);
		}
		for (int32 ToleranceIndex = 0; ToleranceIndex < NumProgressTolerances; ++ToleranceIndex)
		{
			ProgressUpdates[ToleranceIndex] += Other.ProgressUpdates[ToleranceIndex];
		}
		PathChanges += Other.PathChanges;
		PathReplacements += Other.PathReplacements;
		InPlaceReplans += Other.InPlaceReplans;
		PartialPaths += Other.PartialPaths;
		MostPathPoints = FMath::Max(MostPathPoints, Other.MostPathPoints);
		PathPoints += Other.PathPoints;
		PathLengthCm += Other.PathLengthCm;
		PathBytes += Other.PathBytes;
		ReplacementPointsCompared += Other.ReplacementPointsCompared;
		ReplacementPointsShared += Other.ReplacementPointsShared;
		ReplacementsWithSameGoal += Other.ReplacementsWithSameGoal;
		ReversingSeconds += Other.ReversingSeconds;
		PivotingSeconds += Other.PivotingSeconds;
		StuckSeconds += Other.StuckSeconds;
		TickThrottledMovingSeconds += Other.TickThrottledMovingSeconds;
		Jumps += Other.Jumps;
		LateralCm.Merge(Other.LateralCm);
		LateralAlignedCm.Merge(Other.LateralAlignedCm);
		LateralToPursuitLineCm.Merge(Other.LateralToPursuitLineCm);
		YawVersusTangentDeg.Merge(Other.YawVersusTangentDeg);
		for (int32 RateIndex = 0; RateIndex < NumYawFollowRates; ++RateIndex)
		{
			YawFollowErrorDeg[RateIndex].Merge(Other.YawFollowErrorDeg[RateIndex]);
		}
	}

	double FKindStats::GetFallbackShare() const
	{
		return RTSPathAdherencePrivate::SafeDivide(
			NoPathMovingSeconds + OffPathSeconds[FallbackOffPathLimitIndex], MovingSeconds);
	}

	double FKindStats::GetPathPlusProgressBytesPerSecond(const int32 ToleranceIndex) const
	{
		if (ToleranceIndex < 0 || ToleranceIndex >= NumProgressTolerances)
		{
			return 0.0;
		}
		const double MessageBytes = static_cast<double>(PathBytes)
			+ static_cast<double>(ProgressUpdates[ToleranceIndex]) * ProgressUpdateBytes;
		const double KeyframeBytesPerSecond = static_cast<double>(KeyframeBytes) * KeyframesPerSecond;
		return RTSPathAdherencePrivate::SafeDivide(MessageBytes, MovingSeconds)
			+ GetFallbackShare() * KeyframeBytesPerSecond;
	}

	const TCHAR* GetKindName(const EUnitKind Kind)
	{
		switch (Kind)
		{
		case EUnitKind::TrackedVehicle: return TEXT("tracked_vehicle");
		case EUnitKind::WheeledVehicle: return TEXT("wheeled_truck_harvester");
		case EUnitKind::Soldier: return TEXT("infantry_soldier");
		case EUnitKind::SquadCentre: return TEXT("squad_centre");
		case EUnitKind::TeamWeaponCrew: return TEXT("team_weapon_crew");
		case EUnitKind::TeamWeaponGun: return TEXT("team_weapon_gun");
		default: return TEXT("unknown");
		}
	}

	FString FormatKindLine(const TCHAR* KindName, const FKindStats& Stats, const bool bIsFinal,
	                       const double ElapsedSeconds)
	{
		using namespace RTSPathAdherencePrivate;
		const double Moving = Stats.MovingSeconds;
		return FString::Printf(
			TEXT("RTS_PATH_ADHERENCE kind=%s final=%d t=%.1f units=%d moving_unit_seconds=%.1f")
			TEXT(" lateral_p50_cm=%.0f lateral_p95_cm=%.0f lateral_max_cm=%.0f")
			TEXT(" lateral_percentile_limit_cm=%.0f lateral_over_limit_pct=%.2f")
			TEXT(" offpath30_pct=%.2f offpath60_pct=%.2f offpath120_pct=%.2f no_path_moving_pct=%.2f")
			TEXT(" progress_updates_per_s_tol25=%.3f tol50=%.3f tol100=%.3f")
			TEXT(" replans_per_s=%.4f path_points_avg=%.1f path_bytes_per_s=%.2f")
			TEXT(" yaw_vs_tangent_p50_deg=%.0f p95=%.0f yaw_follow_error_p95_deg=%.0f reversing_pct=%.2f"),
			KindName, bIsFinal ? 1 : 0, ElapsedSeconds, Stats.UnitsThatMoved, Moving,
			Stats.LateralCm.GetPercentile(0.5f), Stats.LateralCm.GetPercentile(0.95f), Stats.LateralCm.GetMax(),
			Stats.LateralCm.GetLimit(), PercentFactor * Stats.LateralCm.GetOverflowShare(),
			PercentFactor * SafeDivide(Stats.OffPathSeconds[0], Moving),
			PercentFactor * SafeDivide(Stats.OffPathSeconds[1], Moving),
			PercentFactor * SafeDivide(Stats.OffPathSeconds[2], Moving),
			PercentFactor * SafeDivide(Stats.NoPathMovingSeconds, Moving),
			SafeDivide(static_cast<double>(Stats.ProgressUpdates[0]), Moving),
			SafeDivide(static_cast<double>(Stats.ProgressUpdates[1]), Moving),
			SafeDivide(static_cast<double>(Stats.ProgressUpdates[2]), Moving),
			SafeDivide(static_cast<double>(Stats.PathChanges), Moving),
			SafeDivide(static_cast<double>(Stats.PathPoints), static_cast<double>(Stats.PathChanges)),
			SafeDivide(static_cast<double>(Stats.PathBytes), Moving),
			Stats.YawVersusTangentDeg.GetPercentile(0.5f), Stats.YawVersusTangentDeg.GetPercentile(0.95f),
			Stats.YawFollowErrorDeg[0].GetPercentile(0.95f),
			PercentFactor * SafeDivide(Stats.ReversingSeconds, Moving));
	}

	FString FormatDetailLine(const TCHAR* KindName, const FKindStats& Stats, const bool bIsFinal,
	                         const double ElapsedSeconds)
	{
		using namespace RTSPathAdherencePrivate;
		const double Moving = Stats.MovingSeconds;
		const double Changes = static_cast<double>(Stats.PathChanges);
		FString Line = FString::Printf(
			TEXT("RTS_PATH_ADHERENCE DETAIL kind=%s final=%d t=%.1f moving_with_path_unit_seconds=%.1f")
			TEXT(" path_len_avg_cm=%.0f path_points_max=%d path_partial_pct=%.1f")
			TEXT(" path_replacements_per_s=%.4f inplace_replans_per_s=%.4f")
			TEXT(" replan_same_points_pct=%.1f replan_same_goal_pct=%.1f"),
			KindName, bIsFinal ? 1 : 0, ElapsedSeconds, Stats.MovingWithPathSeconds,
			SafeDivide(Stats.PathLengthCm, Changes), Stats.MostPathPoints,
			PercentFactor * SafeDivide(static_cast<double>(Stats.PartialPaths), Changes),
			SafeDivide(static_cast<double>(Stats.PathReplacements), Moving),
			SafeDivide(static_cast<double>(Stats.InPlaceReplans), Moving),
			PercentFactor * SafeDivide(static_cast<double>(Stats.ReplacementPointsShared),
			                           static_cast<double>(Stats.ReplacementPointsCompared)),
			PercentFactor * SafeDivide(static_cast<double>(Stats.ReplacementsWithSameGoal),
			                           static_cast<double>(Stats.PathReplacements)));
		for (int32 LimitIndex = 0; LimitIndex < NumOffPathLimits; ++LimitIndex)
		{
			const int32 LimitCm = FMath::RoundToInt32(OffPathLimitsCm[LimitIndex]);
			Line += FString::Printf(
				TEXT(" offpath%d_episodes=%d offpath%d_avg_s=%.2f offpath%d_longest_s=%.1f"),
				LimitCm, Stats.OffPathEpisodes[LimitIndex],
				LimitCm, SafeDivide(Stats.OffPathSeconds[LimitIndex],
				                    static_cast<double>(Stats.OffPathEpisodes[LimitIndex])),
				LimitCm, Stats.LongestOffPathEpisodeSeconds[LimitIndex]);
		}
		Line += FString::Printf(
			TEXT(" no_path_pushed_gun_pct=%.2f tick_throttled_pct=%.2f jumps=%d pivoting_unit_seconds=%.1f stuck_unit_seconds=%.1f")
			TEXT(" yaw_follow_error_p50_deg=%.0f yaw_follow_error_p95_rate60_deg=%.0f")
			TEXT(" yaw_follow_error_p95_rate120_deg=%.0f fallback_pct=%.2f")
			TEXT(" d9_bytes_per_s_tol25=%.1f d9_bytes_per_s_tol50=%.1f d9_bytes_per_s_tol100=%.1f")
			TEXT(" naive_keyframe_every_tick_bytes_per_s=%d"),
			PercentFactor * SafeDivide(Stats.NoPathPushedGunSeconds, Moving),
			PercentFactor * SafeDivide(Stats.TickThrottledMovingSeconds, Moving), Stats.Jumps, Stats.PivotingSeconds,
			Stats.StuckSeconds,
			Stats.YawFollowErrorDeg[0].GetPercentile(0.5f), Stats.YawFollowErrorDeg[1].GetPercentile(0.95f),
			Stats.YawFollowErrorDeg[2].GetPercentile(0.95f), PercentFactor * Stats.GetFallbackShare(),
			Stats.GetPathPlusProgressBytesPerSecond(0), Stats.GetPathPlusProgressBytesPerSecond(1),
			Stats.GetPathPlusProgressBytesPerSecond(2), KeyframeBytes * KeyframesPerSecond);
		Line += FString::Printf(
			TEXT(" aligned_pct_of_with_path=%.2f lateral_aligned_p50_cm=%.0f lateral_aligned_p95_cm=%.0f")
			TEXT(" lateral_aligned_over_limit_pct=%.2f lateral_to_pursuit_line_p50_cm=%.0f")
			TEXT(" lateral_to_pursuit_line_p95_cm=%.0f lateral_to_pursuit_line_over_limit_pct=%.2f")
			TEXT(" no_path_coasting_pct=%.2f no_path_paused_or_waiting_pct=%.2f")
			TEXT(" closest_on_later_segment_pct_of_with_path=%.2f"),
			PercentFactor * SafeDivide(Stats.AlignedSeconds, Stats.MovingWithPathSeconds),
			Stats.LateralAlignedCm.GetPercentile(0.5f), Stats.LateralAlignedCm.GetPercentile(0.95f),
			PercentFactor * Stats.LateralAlignedCm.GetOverflowShare(),
			Stats.LateralToPursuitLineCm.GetPercentile(0.5f), Stats.LateralToPursuitLineCm.GetPercentile(0.95f),
			PercentFactor * Stats.LateralToPursuitLineCm.GetOverflowShare(),
			PercentFactor * SafeDivide(Stats.NoPathCoastingSeconds, Moving),
			PercentFactor * SafeDivide(Stats.NoPathPausedOrWaitingSeconds, Moving),
			PercentFactor * SafeDivide(Stats.ClosestAheadSeconds, Stats.MovingWithPathSeconds));
		return Line;
	}
}

#endif // RTS_WITH_MAP_TESTS
