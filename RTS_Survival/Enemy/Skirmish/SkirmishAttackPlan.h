#pragma once

#include "CoreMinimal.h"

enum class ERTSGameDifficulty : uint8;
enum class ESkirmishPersonality : uint8;
struct FSkirmishAttackStyle;

/** How a skirmish side may split one attack over several parts of an enemy base. */
struct FSkirmishAttackSplitRule
{
	// Most groups one attack is split into; 1 = never split.
	int32 MaxProngs = 1;
	// Chance per wave that could go out to send it as a split attack.
	float SplitChance = 0.f;
};

/** A wave that rolled a split attack and waits, for a bounded time, until the pool can fill two groups. */
struct FSkirmishSplitHold
{
	double HeldSince = 0.0;
	bool bActive = false;
};

enum class ESkirmishSplitStep : uint8
{
	SendSingle,
	SendSplit,
	Hold
};

struct FSkirmishSplitDecision
{
	ESkirmishSplitStep Step = ESkirmishSplitStep::SendSingle;
	// Groups to send when Step is SendSplit.
	int32 Prongs = 1;
};

/** What the staged groups of a split attack do this update. */
enum class ESkirmishStagingStep : uint8
{
	Wait,
	LaunchAllStaged,
	LaunchContact,
	LaunchTimeout
};

/** Everything USkirmishScoutingComponent needs to know about one wave to decide on a split. */
struct FSkirmishSplitWave
{
	// Structures of the target base far enough apart to take a group each.
	int32 TargetCount = 0;
	// Free units in the pool now.
	int32 FreeUnits = 0;
	// The most units this wave may take (grown for a saved wave).
	int32 MaximumGroup = 0;
	// Units every group needs at least.
	int32 UnitsPerProng = 0;
	// A saved (massed) wave never waits a second time for a split.
	bool bIsMassedWave = false;
	// The gap between two waves; bounds the hold.
	double Cooldown = 0.0;
};

/**
 * @brief The planning of a split attack, free of world access so unit tests can drive every rule: which structures
 * of a base get a group, how many groups a wave can fill, where each gathers and when all of them go in.
 * USkirmishScoutingComponent feeds it and carries out the result.
 */
namespace SkirmishAttackPlan
{
	// A group smaller than this is no attack, whatever the personality's own minimum is (Aggressive: 1).
	constexpr int32 MinUnitsPerProng = 2;
	constexpr int32 MaxProngsAllowed = 3;
	// Two structures closer than this are the same part of a base: one group reaches both.
	constexpr double MinTargetSeparation = 3000.0;
	// Groups gather this far outside the outermost known structure, out of reach of the base's guns.
	constexpr double StagingStandOff = 8000.0;
	// A group flanks at most this far round the base from the attacker's own side, so it never has to cross the
	// base to reach its gathering point.
	constexpr double MaxFlankDegrees = 100.0;
	// Gathering points of two groups lie at least this far apart round the base: they come in from different sides.
	constexpr double MinStagingSeparationDegrees = 50.0;
	// A wave waits at most this many cooldowns for the units of a split attack, then goes as a normal wave.
	constexpr double SplitHoldMaxCooldowns = 2.0;
	// A unit this close to its gathering point has arrived.
	constexpr double StagingArrivedRadius = 3000.0;
	// Game seconds from the staging order after which every group goes in, gathered or not.
	constexpr double StagingTimeoutSeconds = 150.0;
	// No launch decision before this: an order given this update has not started yet, so the unit still reads idle.
	constexpr double StagingFirstCheckSeconds = 6.0;

	/** @return The personality's own rule: Aggressive splits most, Steamroller keeps one fist. */
	RTS_SURVIVAL_API FSkirmishAttackSplitRule GetPersonalitySplitRule(ESkirmishPersonality Personality);

	/**
	 * @brief The rule a side attacks with: the personality's, or its picked option's, unless something forbids splits.
	 * @param Personality The side's personality.
	 * @param bIsTurtle The Turtle build focus attacks rarely and in one group.
	 * @param StyleOverride The picked personality option's attack style, or null.
	 * @param Difficulty The match difficulty; New To RTS never splits.
	 * @return The rule, with MaxProngs 1 when the side may not split.
	 */
	RTS_SURVIVAL_API FSkirmishAttackSplitRule ResolveSplitRule(ESkirmishPersonality Personality, bool bIsTurtle,
		const FSkirmishAttackStyle* StyleOverride, ERTSGameDifficulty Difficulty);

	/** @return Units every group of a split attack needs: the personality's unsaved minimum, at least two. */
	RTS_SURVIVAL_API int32 GetUnitsPerProng(int32 UnmassedMinimum);

	/**
	 * @brief Picks the structures a split attack goes at: the one nearest to the attacker first (the main group's),
	 * then each time the structure furthest from those already picked.
	 * @param Structures Last seen locations of one player's structures.
	 * @param AttackerBase Where the attacking side's base lies.
	 * @param MaxTargets The most structures to pick.
	 * @return Indices into Structures, main target first; every pair lies at least MinTargetSeparation apart.
	 */
	RTS_SURVIVAL_API TArray<int32> ChooseProngTargets(TConstArrayView<FVector> Structures, const FVector& AttackerBase,
		int32 MaxTargets);

	/**
	 * @brief One wave's split decision; the roll is passed in so tests can drive it.
	 * @param InOutHold The side's pending split, started and ended here.
	 * @param Rule The side's split rule.
	 * @param Wave What this wave has to work with.
	 * @param SplitRoll Uniform 0..1 roll compared with the rule's chance; only read when no hold is pending.
	 * @param Now World time.
	 * @return SendSplit with the number of groups, Hold while the pool is short, else SendSingle.
	 */
	RTS_SURVIVAL_API FSkirmishSplitDecision StepSplit(FSkirmishSplitHold& InOutHold, const FSkirmishAttackSplitRule& Rule,
		const FSkirmishSplitWave& Wave, float SplitRoll, double Now);

	/** @return Units per group, main group first; the main group gets what does not divide evenly. */
	RTS_SURVIVAL_API TArray<int32> SplitGroupSizes(int32 GroupSize, int32 Prongs);

	/**
	 * @param Structures Last seen locations of one player's structures.
	 * @param OutRadius Receives the distance from the centre to the outermost structure.
	 * @return The centre of the structures.
	 */
	RTS_SURVIVAL_API FVector GetBaseCentre(TConstArrayView<FVector> Structures, double& OutRadius);

	/**
	 * @brief On which side of the base each group gathers, as degrees round the base centre away from the
	 * attacker's own side: toward its target, never further round than MaxFlankDegrees, and apart from the others.
	 * @param TargetLocations The picked structures, main target first.
	 * @param BaseCentre Centre of the target base.
	 * @param AttackerBase Where the attacking side's base lies.
	 * @return One signed offset per target, in the same order.
	 */
	RTS_SURVIVAL_API TArray<double> GetStagingBearingOffsets(TConstArrayView<FVector> TargetLocations,
		const FVector& BaseCentre, const FVector& AttackerBase);

	/**
	 * @param BaseCentre Centre of the target base.
	 * @param BaseRadius Distance from the centre to its outermost structure.
	 * @param AttackerBase Where the attacking side's base lies.
	 * @param BearingOffsetDegrees From GetStagingBearingOffsets.
	 * @param StandOff How far outside the base's outermost structure the group gathers.
	 * @return The gathering point on that bearing.
	 */
	RTS_SURVIVAL_API FVector GetStagingLocation(const FVector& BaseCentre, double BaseRadius, const FVector& AttackerBase,
		double BearingOffsetDegrees, double StandOff = StagingStandOff);

	/** @return True when every living unit of a group has arrived or stopped; an empty group is never staged. */
	RTS_SURVIVAL_API bool GetIsProngStaged(int32 UnitsAlive, int32 UnitsArrivedOrStopped);

	/**
	 * @brief Whether the gathered groups go in: all together once every group is in place, at once when one of them
	 * is in a fight (the surprise is gone), and in any case after the timeout.
	 * @param ProngsStaged GetIsProngStaged per group.
	 * @param bAnyProngInContact A unit of some group is in combat.
	 * @param SecondsStaging Game seconds since the staging order.
	 * @return Wait, or why the groups launch.
	 */
	RTS_SURVIVAL_API ESkirmishStagingStep StepStaging(TConstArrayView<bool> ProngsStaged, bool bAnyProngInContact,
		double SecondsStaging);

	RTS_SURVIVAL_API const TCHAR* ToString(ESkirmishStagingStep Step);
}
