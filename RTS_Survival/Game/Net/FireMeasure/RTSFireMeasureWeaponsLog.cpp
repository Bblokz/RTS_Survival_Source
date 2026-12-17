// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTSFireMeasureWeapons.h"

#if RTS_WITH_MAP_TESTS

DEFINE_LOG_CATEGORY_STATIC(LogRTSFireMeasureWeapons, Log, All);

namespace RTSFireMeasureWeaponsLogPrivate
{
	double PerSecond(const double Count, const double Seconds)
	{
		return Seconds > 0.0 ? Count / Seconds : 0.0;
	}

	double PerSecond(const int64 Count, const double Seconds)
	{
		return PerSecond(static_cast<double>(Count), Seconds);
	}

	/** @return Percent. */
	double Share(const int64 Part, const double Whole)
	{
		return Whole > 0.0 ? 100.0 * static_cast<double>(Part) / Whole : 0.0;
	}
}

namespace RTSFireMeasure
{
	void FWeaponFireMeasure::LogStats(const bool bIsFinal, const double ElapsedSeconds) const
	{
		for (int32 KindIndex = 0; KindIndex < NumWeaponKinds; ++KindIndex)
		{
			const FKindFireStats& Stats = M_Stats[KindIndex];
			// A kind no weapon of the map belongs to is only listed at the end.
			const bool bIsEmpty = Stats.WeaponsSeen == 0 && Stats.Shots == 0 && Stats.ShellsLaunched == 0;
			if (bIsEmpty && not bIsFinal)
			{
				continue;
			}
			LogKindLine(static_cast<EWeaponKind>(KindIndex), Stats, bIsFinal, ElapsedSeconds);
		}
		LogOverallLine(bIsFinal, ElapsedSeconds);
		LogBytesLine(bIsFinal, ElapsedSeconds);
	}

	void FWeaponFireMeasure::LogKindLine(const EWeaponKind Kind, const FKindFireStats& Stats, const bool bIsFinal,
	                                     const double ElapsedSeconds) const
	{
		using namespace RTSFireMeasureWeaponsLogPrivate;
		const int64 Rounds = Stats.GetRounds(Kind);
		const int64 DamageEvents = Stats.DamageOnUnits + Stats.DamageOnOthers;
		const int64 TargetChanges = Stats.TargetsAcquired + Stats.TargetsSwitched + Stats.TargetsLost;
		UE_LOG(LogRTSFireMeasureWeapons, Display,
		       TEXT("RTS_FIRE_MEASURE kind=%s final=%d seconds=%.1f design=%s weapons=%d weapons_that_fired=%d")
		       TEXT(" shots=%lld shots_per_s=%.2f shots_per_firing_weapon_s=%.2f shells_launched=%lld impacts=%lld")
		       TEXT(" bursts=%lld bursts_per_s=%.2f")
		       TEXT(" state_starts=%lld of_which_retargets=%lld state_stops=%lld state_events_per_s=%.2f")
		       TEXT(" through_reload_state_starts=%lld through_reload_state_stops=%lld through_reload_state_events_per_s=%.2f")
		       TEXT(" targets_acquired=%lld targets_switched=%lld targets_lost=%lld target_changes_per_s=%.2f")
		       TEXT(" target_changes_per_weapon_s_with_target=%.3f")
		       TEXT(" damage_on_units=%lld damage_on_others=%lld kills=%lld impacts_without_damage_estimate=%lld")
		       TEXT(" armor_hits=%lld armor_bounces=%lld")
		       TEXT(" naive_bytes_per_s=%.1f design_bytes_per_s=%.1f design_through_reload_bytes_per_s=%.1f"),
		       GetWeaponKindName(Kind), bIsFinal ? 1 : 0, ElapsedSeconds,
		       GetIsReplayedShotKind(Kind) ? TEXT("d14_replayed_shell") : TEXT("d15_firing_state"), Stats.WeaponsSeen,
		       Stats.WeaponsThatFired, Stats.Shots, PerSecond(Stats.Shots, ElapsedSeconds),
		       PerSecond(Stats.Shots, static_cast<double>(Stats.FiringWeaponSeconds)), Stats.ShellsLaunched, Rounds,
		       Stats.Bursts, PerSecond(Stats.Bursts, ElapsedSeconds), Stats.StateStarts[0], Stats.StateRetargets[0],
		       Stats.StateStops[0],
		       PerSecond(Stats.StateStarts[0] + Stats.StateStops[0], ElapsedSeconds), Stats.StateStarts[1],
		       Stats.StateStops[1], PerSecond(Stats.StateStarts[1] + Stats.StateStops[1], ElapsedSeconds),
		       Stats.TargetsAcquired, Stats.TargetsSwitched, Stats.TargetsLost,
		       PerSecond(TargetChanges, ElapsedSeconds), PerSecond(TargetChanges, Stats.TargetHeldSeconds),
		       Stats.DamageOnUnits, Stats.DamageOnOthers, Stats.Kills, FMath::Max<int64>(0, Rounds - DamageEvents),
		       Stats.ArmorHits, Stats.ArmorBounces, PerSecond(Stats.GetNaiveBytes(Kind), ElapsedSeconds),
		       PerSecond(Stats.GetReplayedBytes(Kind) + Stats.GetFiringStateBytes(Kind, 0), ElapsedSeconds),
		       PerSecond(Stats.GetReplayedBytes(Kind) + Stats.GetFiringStateBytes(Kind, 1), ElapsedSeconds));
	}

	void FWeaponFireMeasure::LogOverallLine(const bool bIsFinal, const double ElapsedSeconds) const
	{
		using namespace RTSFireMeasureWeaponsLogPrivate;
		const FKindFireStats Overall = GetOverall();
		const int64 AimChanges = M_AimTargetsAcquired + M_AimTargetsSwitched + M_AimTargetsLost;
		UE_LOG(LogRTSFireMeasureWeapons, Display,
		       TEXT("RTS_FIRE_MEASURE kind=overall final=%d seconds=%.1f weapons=%d weapons_that_fired=%d")
		       TEXT(" aiming_things=%d shots=%lld shots_per_s=%.2f shots_per_firing_weapon_s=%.2f shells_launched=%lld")
		       TEXT(" shell_flights_ended=%lld shells_in_flight_p50=%d p95=%d max=%d mean=%.2f")
		       TEXT(" bursts_per_s=%.2f state_events_per_s=%.2f through_reload_state_events_per_s=%.2f")
		       TEXT(" weapon_target_changes_per_s=%.2f aim_targets_acquired=%lld aim_targets_switched=%lld")
		       TEXT(" aim_targets_lost=%lld aim_target_changes_per_s=%.2f")
		       TEXT(" damage_events=%lld damage_events_per_s=%.2f damage_without_known_weapon_kind=%lld")
		       TEXT(" deaths=%lld deaths_per_s=%.3f armor_hits=%lld armor_bounces=%lld")
		       TEXT(" weapons_firing_in_1s_p50=%d p95=%d max=%d mean=%.2f")
		       TEXT(" units_in_combat_p50=%d p95=%d max=%d mean=%.2f unit_combat_seconds=%lld"),
		       bIsFinal ? 1 : 0, ElapsedSeconds, Overall.WeaponsSeen, Overall.WeaponsThatFired, M_Aims.Num(),
		       GetTotalShots(), PerSecond(GetTotalShots(), ElapsedSeconds),
		       PerSecond(Overall.Shots, static_cast<double>(Overall.FiringWeaponSeconds)), Overall.ShellsLaunched,
		       M_ShellFlightsEnded, M_ShellsInFlight.GetPercentile(0.5f), M_ShellsInFlight.GetPercentile(0.95f),
		       M_ShellsInFlight.GetMax(), M_ShellsInFlight.GetMean(), PerSecond(Overall.Bursts, ElapsedSeconds),
		       PerSecond(Overall.StateStarts[0] + Overall.StateStops[0], ElapsedSeconds),
		       PerSecond(Overall.StateStarts[1] + Overall.StateStops[1], ElapsedSeconds),
		       PerSecond(Overall.TargetsAcquired + Overall.TargetsSwitched + Overall.TargetsLost, ElapsedSeconds),
		       M_AimTargetsAcquired, M_AimTargetsSwitched, M_AimTargetsLost, PerSecond(AimChanges, ElapsedSeconds),
		       M_DamageEvents, PerSecond(M_DamageEvents, ElapsedSeconds), M_UnattributedDamageEvents, M_Deaths,
		       PerSecond(M_Deaths, ElapsedSeconds), Overall.ArmorHits, Overall.ArmorBounces,
		       M_WeaponsFiringPerWindow.GetPercentile(0.5f), M_WeaponsFiringPerWindow.GetPercentile(0.95f),
		       M_WeaponsFiringPerWindow.GetMax(), M_WeaponsFiringPerWindow.GetMean(),
		       M_UnitsInCombat.GetPercentile(0.5f), M_UnitsInCombat.GetPercentile(0.95f), M_UnitsInCombat.GetMax(),
		       M_UnitsInCombat.GetMean(), M_UnitCombatSeconds);
	}

	void FWeaponFireMeasure::LogBytesLine(const bool bIsFinal, const double ElapsedSeconds) const
	{
		using namespace RTSFireMeasureWeaponsLogPrivate;
		int64 NaiveFireBytes = 0;
		int64 ReplayedBytes = 0;
		int64 StateBytes[NumFiringStateRules] = {};
		for (int32 KindIndex = 0; KindIndex < NumWeaponKinds; ++KindIndex)
		{
			const EWeaponKind Kind = static_cast<EWeaponKind>(KindIndex);
			NaiveFireBytes += M_Stats[KindIndex].GetNaiveBytes(Kind);
			ReplayedBytes += M_Stats[KindIndex].GetReplayedBytes(Kind);
			StateBytes[0] += M_Stats[KindIndex].GetFiringStateBytes(Kind, 0);
			StateBytes[1] += M_Stats[KindIndex].GetFiringStateBytes(Kind, 1);
		}
		const int64 DamageBytes = M_DamageEvents * DamageEventBytes;
		const int64 DeathBytes = M_Deaths * DeathEventBytes;
		const int64 AimBytes = (M_AimTargetsAcquired + M_AimTargetsSwitched + M_AimTargetsLost) * AimTargetBytes;
		const double NaiveTotal = static_cast<double>(NaiveFireBytes + DamageBytes + DeathBytes);
		const double DesignTotal = static_cast<double>(ReplayedBytes + StateBytes[0] + DamageBytes + DeathBytes);
		const double DesignThroughReloadTotal = static_cast<double>(ReplayedBytes + StateBytes[1] + DamageBytes + DeathBytes);
		const double UnitCombatSeconds = static_cast<double>(M_UnitCombatSeconds);
		UE_LOG(LogRTSFireMeasureWeapons, Display,
		       TEXT("RTS_FIRE_MEASURE BYTES final=%d seconds=%.1f all_naive_bytes_per_s=%.1f d14_d15_bytes_per_s=%.1f")
		       TEXT(" d14_d15_states_through_reload_bytes_per_s=%.1f")
		       TEXT(" all_naive_bytes_per_unit_in_combat_s=%.2f d14_d15_bytes_per_unit_in_combat_s=%.2f")
		       TEXT(" d14_d15_split_bytes_per_s:replayed_shells=%.1f firing_states=%.1f damage=%.1f deaths=%.1f")
		       TEXT(" d14_d15_split_pct:replayed_shells=%.1f firing_states=%.1f damage=%.1f deaths=%.1f")
		       TEXT(" all_naive_split_bytes_per_s:shots_and_impacts=%.1f damage=%.1f deaths=%.1f")
		       TEXT(" not_in_any_total_aim_target_bytes_per_s=%.1f")
		       TEXT(" assumptions=naive_shot_%d_bytes_plus_impact_%d_bytes_one_impact_per_round,")
		       TEXT("d14_launch_%d_bytes_plus_impact_%d_bytes_per_shell,d15_state_start_%d_bytes_stop_%d_bytes,")
		       TEXT("a_d15_state_ends_after_%.1f_fire_intervals_without_a_shot_or_on_a_new_target,")
		       TEXT("a_new_target_while_firing_is_one_start_and_no_stop,")
		       TEXT("through_reload_takes_the_reload_time_as_the_interval_when_it_is_longer,")
		       TEXT("damage_event_%d_bytes_death_%d_bytes_in_every_design,aim_target_change_%d_bytes,")
		       TEXT("no_packet_or_unit_addressing_overhead,a_unit_is_in_combat_for_%.0f_s_after_it_fired_or_lost_health"),
		       bIsFinal ? 1 : 0, ElapsedSeconds, PerSecond(NaiveTotal, ElapsedSeconds),
		       PerSecond(DesignTotal, ElapsedSeconds), PerSecond(DesignThroughReloadTotal, ElapsedSeconds),
		       PerSecond(NaiveTotal, UnitCombatSeconds), PerSecond(DesignTotal, UnitCombatSeconds),
		       PerSecond(ReplayedBytes, ElapsedSeconds), PerSecond(StateBytes[0], ElapsedSeconds),
		       PerSecond(DamageBytes, ElapsedSeconds), PerSecond(DeathBytes, ElapsedSeconds),
		       Share(ReplayedBytes, DesignTotal), Share(StateBytes[0], DesignTotal), Share(DamageBytes, DesignTotal),
		       Share(DeathBytes, DesignTotal), PerSecond(NaiveFireBytes, ElapsedSeconds),
		       PerSecond(DamageBytes, ElapsedSeconds), PerSecond(DeathBytes, ElapsedSeconds),
		       PerSecond(AimBytes, ElapsedSeconds), NaiveShotBytes, NaiveImpactBytes, ReplayedLaunchBytes,
		       ReplayedImpactBytes, FiringStateStartBytes, FiringStateStopBytes, FiringStateGapFactor, DamageEventBytes,
		       DeathEventBytes, AimTargetBytes, CombatHoldSeconds);
	}
}

#endif // RTS_WITH_MAP_TESTS
