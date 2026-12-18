// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "SkirmishPersonality.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"

#include "SkirmishPersonalitySettings.generated.h"

class UStrategicAISubAction;

/**
 * How many idle units a skirmish AI sends per attack and how long it waits before the next one. Values are clamped to
 * the personality's own range (SkirmishDecisionTree::ClampAttackStyle), so an option can vary the tempo but an
 * Aggressive AI always attacks small and often and a Defensive one large and rarely.
 */
USTRUCT(BlueprintType)
struct FSkirmishAttackStyle
{
	GENERATED_BODY()

	// The AI waits until it has at least this many idle combat units before it attacks or scouts with a group.
	// Ranges: Balanced 2-4, Aggressive 1-3, Defensive 4-6, Steamroller 5-8.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Attacks", meta = (ClampMin = "1"))
	int32 MinUnitsPerAttack = 2;

	// It sends at most this many idle units in one attack.
	// Ranges: Balanced 5-9, Aggressive 3-6, Defensive 7-12, Steamroller 10-16.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Attacks", meta = (ClampMin = "1"))
	int32 MaxUnitsPerAttack = 6;

	// Game seconds after issuing an attack before the next one.
	// Ranges: Balanced 25-40, Aggressive 10-25, Defensive 45-80, Steamroller 35-60.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Attacks", meta = (ClampMin = "0.0"))
	float CooldownSeconds = 30.f;

	// Off: the personality's own rule for splitting an attack over several parts of the enemy base
	// (SkirmishAttackPlan::GetPersonalitySplitRule). On: the two values below.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Split attacks")
	bool bOverrideSplitAttacks = false;

	// Most groups one attack is split into; 1 = never split. Every group needs at least two units.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Split attacks",
		meta = (EditCondition = "bOverrideSplitAttacks", ClampMin = "1", ClampMax = "3"))
	int32 MaxAttackProngs = 2;

	// Chance per attack to go as a split attack; the groups gather round the base and go in together.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Split attacks",
		meta = (EditCondition = "bOverrideSplitAttacks", ClampMin = "0.0", ClampMax = "1.0"))
	float SplitAttackChance = 0.5f;

	// Off: the personality's own chance to raid harvesters (SkirmishAttackJudgement::GetPersonalityRule). On: the
	// chance below. Turtle and New To RTS never raid.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Harvester raids")
	bool bOverrideRaids = false;

	// Chance per attack that two or three light vehicles raid a known harvester while the main wave goes.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Harvester raids",
		meta = (EditCondition = "bOverrideRaids", ClampMin = "0.0", ClampMax = "1.0"))
	float RaidChance = 0.5f;
};

/**
 * One way a personality can play: extras on top of the personality's fixed core. The core (its main actions, the
 * attack-versus-defend balance, the strategic behaviour and the attack tempo range) is set in code and cannot be
 * changed here. At match start every skirmish AI picks one option of its personality at random by Weight.
 */
USTRUCT(BlueprintType)
struct FSkirmishPersonalityOption
{
	GENERATED_BODY()

	// Shown in the match log (RTS_SKIRMISH_PERSONALITY_OPTION).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Option")
	FName Name = NAME_None;

	// Relative chance against the other options of the same personality; 0 = never picked.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Option", meta = (ClampMin = "0.0"))
	float Weight = 1.f;

	// Actions added to the personality's fixed Attack action. In skirmish they set training pressure: each asks for a
	// unit family (Focus Pressure) and role (Specialty Pressure), weighted by its Score.
	UPROPERTY(EditAnywhere, Instanced, BlueprintReadOnly, Category = "Actions")
	TArray<TObjectPtr<UStrategicAISubAction>> ExtraAttackActions;

	// Actions added to the personality's fixed Defend action (Defend Base with another focus, for example).
	UPROPERTY(EditAnywhere, Instanced, BlueprintReadOnly, Category = "Actions")
	TArray<TObjectPtr<UStrategicAISubAction>> ExtraDefendActions;

	// Units: filled = the AI only trains these squads (still only those its buildings unlock). Empty = every squad
	// of its roster.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Units")
	TArray<ESquadSubtype> OnlyTrainSquads;

	// Filled = the AI only trains these tanks and vehicles. Empty = every tank of its roster.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Units")
	TArray<ETankSubtype> OnlyTrainTanks;

	// The AI never trains these squads.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Units")
	TArray<ESquadSubtype> NeverTrainSquads;

	// The AI never trains these tanks and vehicles.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Units")
	TArray<ETankSubtype> NeverTrainTanks;

	// Off: the personality's own attack size and cooldown. On: this tempo, clamped to the personality's range. The
	// Turtle build focus overrides both.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Attacks")
	bool bOverrideAttackStyle = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Attacks", meta = (EditCondition = "bOverrideAttackStyle"))
	FSkirmishAttackStyle AttackStyle;

	/** @return True when any of the unit lists is filled. */
	bool GetHasUnitRules() const
	{
		return not OnlyTrainSquads.IsEmpty() || not OnlyTrainTanks.IsEmpty()
			|| not NeverTrainSquads.IsEmpty() || not NeverTrainTanks.IsEmpty();
	}
};

USTRUCT(BlueprintType)
struct FSkirmishPersonalityOptions
{
	GENERATED_BODY()

	// One is picked at random by weight at match start.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Personality", meta = (TitleProperty = "Name"))
	TArray<FSkirmishPersonalityOption> Options;
};

/**
 * DA_SkirmishAIPersonalities: per skirmish personality, the ways that personality can play on top of its fixed core
 * (extra actions, units, attack tempo). Every skirmish AI picks one at random at match start. A personality without
 * options uses the code defaults (SkirmishDecisionTree), which also vary per match.
 */
UCLASS(BlueprintType)
class RTS_SURVIVAL_API USkirmishPersonalitySettings : public UDataAsset
{
	GENERATED_BODY()

public:
	/**
	 * @brief Picks one usable option (weight above 0) of the personality at random by weight.
	 * @param ForcedIndex 0 or more = that option when it exists, for tests and fixed maps.
	 * @param OutIndex Index of the picked option, INDEX_NONE when none.
	 * @return The option, or null when the personality has none.
	 */
	const FSkirmishPersonalityOption* PickOption(ESkirmishPersonality Personality, int32 ForcedIndex,
	                                             int32& OutIndex) const;

	/** @return Options the personality has in this asset (0 when none). */
	int32 GetOptionCount(ESkirmishPersonality Personality) const;

	/** Editor button: replaces every personality's options with the code defaults (three options each). */
	UFUNCTION(CallInEditor, BlueprintCallable, Category = "Personalities")
	void ResetToDefaultOptions();

	/**
	 * @brief Picks an option by weight from any list.
	 * @return Index of the picked option, INDEX_NONE when no option has a weight above 0.
	 */
	static int32 PickWeightedIndex(const TArray<FSkirmishPersonalityOption>& Options, int32 ForcedIndex);

protected:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Personalities")
	TMap<ESkirmishPersonality, FSkirmishPersonalityOptions> Personalities;
};
