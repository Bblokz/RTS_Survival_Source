// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "SkirmishAbilityLoadoutSettings.h"

/** The ability drawn for one slot at the start of a match. */
struct FSkirmishDrawnAbility
{
	int32 SlotIndex = INDEX_NONE;
	EGlobalAbility Ability = EGlobalAbility::GA_None;
	// The candidate's building, else the slot's; Invalid = none.
	EBuildingExpansionType RequiredBuilding = EBuildingExpansionType::BXT_Invalid;
};

/** One ability the AI sent, kept for tests and logs. */
struct FSkirmishAbilityExecution
{
	FName SlotName;
	EGlobalAbility Ability = EGlobalAbility::GA_None;
	ESkirmishAbilityTarget Target = ESkirmishAbilityTarget::Field;
	bool bIsStrike = true;
	// Game seconds into the match when it was sent, and from when its slot was unlocked.
	double MatchSeconds = 0.0;
	double UnlockSeconds = 0.0;
};

/**
 * Pure rules of the skirmish ability loadout, kept apart from the world so automation tests can check them: which
 * slots a difficulty fills and what they draw, and when and where a drawn ability may be used.
 */
namespace SkirmishAbilityLoadoutRules
{
	/**
	 * @brief Draws one candidate per slot the difficulty gets, by weight. A loadout holds every ability once: a slot
	 * whose candidates were all drawn already stays empty.
	 * @param Tuning Slots and candidates.
	 * @param Difficulty Match difficulty.
	 * @param Random Seeded stream, so a test can repeat a draw.
	 * @return The drawn abilities in slot order.
	 */
	TArray<FSkirmishDrawnAbility> DrawLoadout(const FSkirmishAbilityLoadoutTuning& Tuning, ERTSGameDifficulty Difficulty,
	                                         FRandomStream& Random);

	/** @return How many slots the difficulty fills (when every slot has something left to draw). */
	int32 CountSlotsForDifficulty(const FSkirmishAbilityLoadoutTuning& Tuning, ERTSGameDifficulty Difficulty);

	/** @return Game seconds into the match from which the slot's ability may be used on this difficulty. */
	double GetUnlockSeconds(const FSkirmishAbilitySlot& Slot, const FSkirmishAbilityDifficultyTiming& Timing);

	/**
	 * @return Whether the slot may hit a target of this kind at this point of the match. Base targets also need the
	 * difficulty to allow them by then.
	 */
	bool GetMayHitTarget(const FSkirmishAbilitySlot& Slot, const FSkirmishAbilityDifficultyTiming& Timing,
	                     ESkirmishAbilityTarget Target, double MatchSeconds);

	/**
	 * @brief Sorts a target location: near a hostile structure it is a base target (the strictest kind wins), else
	 * near an own structure a defensive one, else a field target.
	 */
	ESkirmishAbilityTarget ClassifyTarget(const FVector& Target, const TArray<FVector>& HostileStructures,
	                                      const TArray<FVector>& OwnStructures, float BaseRadius, float DefensiveRadius);

	const TCHAR* GetTargetName(ESkirmishAbilityTarget Target);
}
