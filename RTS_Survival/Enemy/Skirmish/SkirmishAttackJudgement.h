#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"

enum class ERTSGameDifficulty : uint8;
enum class ESkirmishPersonality : uint8;
struct FSkirmishAttackStyle;

/**
 * How a skirmish side weighs its attacks: how much stronger than what it knows of the target it wants to be, when a
 * wave gives up and comes home, how long it waits for a strong enough wave, and how often it raids harvesters.
 * One per personality in code (SkirmishAttackJudgement::GetPersonalityRule); an option can change only RaidChance.
 */
struct FSkirmishJudgementRule
{
	// Off: waves go as before (no strength check, no retreat, no raids). Off outside lobby matches and on New To RTS.
	bool bEnabled = false;
	// A wave goes only when its strength is at least this times the strength it knows at the target.
	float RequiredStrengthRatio = 1.f;
	// A wave that has this fraction of its starting strength left, or less, comes home when the enemy near it is
	// stronger than what is left.
	float RetreatKeepFraction = 0.4f;
	// A wave comes home at once when the enemy near it is this many times stronger than the wave.
	float OutmatchRatio = 2.f;
	// Game seconds a wave waits for enough strength; then it goes with every free unit.
	double MaxHoldSeconds = 150.0;
	// Chance per wave that a small group of light vehicles raids a known harvester at the same time.
	float RaidChance = 0.f;
};

enum class ESkirmishWaveVerdict : uint8
{
	// Strong enough (or nothing known at the target): go.
	Go,
	// Too weak for what is known at the target: wait for more units.
	Hold,
	// Waited the longest a wave may: go with every free unit.
	GoAfterHold
};

struct FSkirmishWaveJudgement
{
	ESkirmishWaveVerdict Verdict = ESkirmishWaveVerdict::Go;
	// Strength the wave must bring; 0 when nothing is known at the target.
	float RequiredValue = 0.f;
	// Units the wave must take to bring that strength (0 = the personality's own group size will do).
	int32 UnitsNeeded = 0;
};

enum class ESkirmishRetreatReason : uint8
{
	None,
	// Lost most of its strength against an enemy that is now stronger than what is left.
	Losses,
	// Met an enemy far stronger than itself.
	Outmatched
};

/**
 * @brief The attack judgement of a skirmish side, free of world access so unit tests can drive every rule: unit and
 * defence strength, whether a wave is strong enough for its target, when a wave or raid comes home, and whether a
 * harvester raid can be spared. USkirmishScoutingComponent measures the world and carries out the result.
 */
namespace SkirmishAttackJudgement
{
	// A target that beat a wave needs this times that wave's strength next time.
	constexpr float RepelledMargin = 1.25f;
	// How long the memory of a beaten wave lasts: its strength halves every this many game seconds.
	constexpr double RepelledHalfLifeSeconds = 300.0;
	// A repelled wave is remembered against targets this close to where it was sent.
	constexpr double RepelledRadius = 6000.0;
	// Hostile units are remembered this long after they were last seen; harvesters keep to their lanes, so longer.
	constexpr double UnitMemorySeconds = 150.0;
	constexpr double HarvesterMemorySeconds = 240.0;
	// Hostile units and defences this close to a target, or to a wave, count against it.
	constexpr double EngageRadius = 7000.0;
	// Raids: group size, the gap after a raid, and how quickly a raid gives up.
	constexpr int32 RaidMinUnits = 2;
	constexpr int32 RaidMaxUnits = 3;
	constexpr double RaidCooldownSeconds = 75.0;
	// Besides the roll of each wave, a raid is rolled this often between waves and while a wave holds for strength.
	constexpr double RaidRollIntervalSeconds = 30.0;
	// A raiding side trains light tanks until it owns this many light vehicles: one full raid plus one spare. Until
	// then the light-tank bucket keeps at least this times its raid chance of all training pressure (30% at 75%).
	constexpr int32 RaidDetachmentVehicles = RaidMaxUnits + 1;
	constexpr float MaxRaidTrainingShare = 0.4f;
	// A raiding side keeps one full raid of light vehicles out of its main waves, ready for the next harvester.
	constexpr int32 RaidReserveVehicles = RaidMaxUnits;
	// Vehicles below this health go to the side's repair post before they join a wave again; a vehicle not repaired
	// within the time limit (no crew, blocked way) goes back to the pool as it is.
	constexpr float RepairBelowHealthRatio = 0.7f;
	constexpr double MaxRepairStopSeconds = 180.0;
	// A vehicle given up on is not sent to the post again for this long.
	constexpr double RepairRetryCooldownSeconds = 300.0;
	constexpr float RaidKeepFraction = 0.6f;
	constexpr float RaidOutmatchRatio = 1.f;
	// No retreat decision this soon after the wave was sent: its units have not left home yet.
	constexpr double RetreatFirstCheckSeconds = 12.0;
	// A wave still tracked this long after it was sent is forgotten (its units are back or busy elsewhere).
	constexpr double TrackedWaveLifeSeconds = 420.0;

	/** @return The personality's own rule, enabled; Aggressive goes early and stays long, Defensive the reverse. */
	FSkirmishJudgementRule GetPersonalityRule(ESkirmishPersonality Personality);

	/**
	 * @brief The rule a side attacks with.
	 * @param Personality The side's personality.
	 * @param bIsTurtle The Turtle build focus judges like a Defensive side and never raids.
	 * @param StyleOverride The picked personality option's attack style, or null; may set its own raid chance.
	 * @param Difficulty The match difficulty; New To RTS keeps the old reckless waves and never raids.
	 * @param bIsLobbyMatch Placed controllers (the fixture tests) keep the old behaviour.
	 * @return The rule; bEnabled false when the side does not judge its attacks.
	 */
	FSkirmishJudgementRule ResolveRule(ESkirmishPersonality Personality, bool bIsTurtle,
		const FSkirmishAttackStyle* StyleOverride, ERTSGameDifficulty Difficulty, bool bIsLobbyMatch);

	/** @return Strength of a tank by class: light and armoured cars 1, medium and tank destroyers 2, heavy 4. */
	float GetTankValue(ETankSubtype Subtype);

	/** @return Strength of a squad; guns and mortars that cannot move with a wave count for less. */
	float GetSquadValue(ESquadSubtype Subtype);

	/** @return The value scaled by health; a badly damaged unit still counts for a quarter. */
	float ScaleByHealth(float Value, float HealthFraction);

	/** @return Strength of a defensive structure with this many weapons (capped: a fortress is not endless). */
	float GetDefenseValue(int32 WeaponCount);

	/** @return True for the vehicles a harvester raid takes: light tanks and armoured cars. */
	bool GetIsRaidVehicle(ETankSubtype Subtype);

	/** @return A beaten wave's remembered strength, halved every RepelledHalfLifeSeconds. */
	float GetDecayedRepelledValue(float Value, double SecondsSince);

	/**
	 * @param KnownEnemyValue Hostile units and defences the side knows near the target.
	 * @param RepelledValue Decayed strength of waves the target beat (GetDecayedRepelledValue).
	 * @param Rule The side's rule.
	 * @return Strength a wave must bring: the known enemy times the ratio, at least RepelledMargin times a beaten wave.
	 */
	float GetRequiredValue(float KnownEnemyValue, float RepelledValue, const FSkirmishJudgementRule& Rule);

	/**
	 * @brief Whether a wave goes now, waits, or goes with everything after waiting too long.
	 * @param FreeValue Strength of every free unit in the side's pool.
	 * @param FreeUnits How many free units that is.
	 * @param RequiredValue From GetRequiredValue.
	 * @param SecondsHeld Game seconds this wave has already waited.
	 * @param Rule The side's rule.
	 * @return The verdict and the units the wave must take.
	 */
	FSkirmishWaveJudgement JudgeWave(float FreeValue, int32 FreeUnits, float RequiredValue, double SecondsHeld,
		const FSkirmishJudgementRule& Rule);

	/**
	 * @param StartValue The wave's strength when it was sent.
	 * @param CurrentValue What is left of it now.
	 * @param EnemyValue Hostile units and defences the side knows near the wave.
	 * @param KeepFraction Strength left at which a losing wave gives up.
	 * @param OutmatchRatio Enemy strength, as a multiple of the wave's, that sends it home at once.
	 * @return Why the wave comes home, or None.
	 */
	ESkirmishRetreatReason GetRetreatReason(float StartValue, float CurrentValue, float EnemyValue, float KeepFraction,
		float OutmatchRatio);

	/**
	 * @brief A raid may go only when the free units left behind can still make the main wave.
	 * @param FreeUnits Free units in the pool.
	 * @param FreeValue Their strength.
	 * @param RaidUnits Units the raid would take.
	 * @param RaidValue Their strength.
	 * @param MainMinimumUnits The main wave's smallest group.
	 * @param MainRequiredValue Strength the main wave must bring (0 when nothing is known at its target).
	 * @return True when both group size and strength are still there for the main wave.
	 */
	bool GetCanSpareRaid(int32 FreeUnits, float FreeValue, int32 RaidUnits, float RaidValue, int32 MainMinimumUnits,
		float MainRequiredValue);

	/** @return Light vehicles still missing from a raiding side's reserve (0 for a side that does not raid). */
	int32 GetRaidReserveShortfall(bool bSideRaids, int32 VehiclesInReserve);

	/** @return True when a vehicle with this health should stop at the repair post before its next wave. */
	bool GetShouldStopForRepair(float HealthRatio);

	/**
	 * @brief A raiding side trains light tanks until it owns a raid detachment; more so the more it likes to raid.
	 * A share, not an amount: the training buckets grow into the hundreds over a match, so a fixed top-up is lost.
	 * @param RaidChance The side's raid chance (0 for sides that never raid).
	 * @param OwnRaidVehicles Light tanks and armoured cars the side owns now, wherever they are.
	 * @return The least share of all training pressure the light-tank bucket keeps; 0 once the detachment stands.
	 */
	float GetRaidTrainingShare(float RaidChance, int32 OwnRaidVehicles);

	/**
	 * @brief Pressure to add to one bucket so it holds at least this share of all the buckets together.
	 * @param Bucket The bucket's pressure now.
	 * @param Total All buckets together now, this one included.
	 * @param Share Wanted share, below 1.
	 * @return 0 when the bucket already holds its share.
	 */
	float GetTopUpForShare(float Bucket, float Total, float Share);

	const TCHAR* ToString(ESkirmishWaveVerdict Verdict);
	const TCHAR* ToString(ESkirmishRetreatReason Reason);
}
