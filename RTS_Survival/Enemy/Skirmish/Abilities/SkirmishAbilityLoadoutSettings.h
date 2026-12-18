// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansionEnums.h"
#include "RTS_Survival/Game/Difficulty/GameDifficulty.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilityType/EGlobalAbilityType.h"

#include "SkirmishAbilityLoadoutSettings.generated.h"

/** Where an ability lands, seen from the AI that sends it. */
UENUM(BlueprintType)
enum class ESkirmishAbilityTarget : uint8
{
	// Close to the AI's own structures: the player is attacking it there.
	Defensive,
	// Anywhere else that is no hostile base.
	Field,
	// Close to a structure of a hostile player.
	Base
};

/** One ability a slot can hold. */
USTRUCT(BlueprintType)
struct FSkirmishAbilityCandidate
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ability")
	EGlobalAbility Ability = EGlobalAbility::GA_None;

	// Chance to be drawn, relative to the slot's other candidates. 0 = never.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ability", meta = (ClampMin = "0.0"))
	float Weight = 1.f;

	// Only drawn from this difficulty on (the Radixite nuke is Ironman only).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ability")
	ERTSGameDifficulty MinimumDifficulty = ERTSGameDifficulty::NewToRTS;

	// Building the AI must have before this ability may fly; Invalid = the slot's building.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ability")
	EBuildingExpansionType RequiredBuilding = EBuildingExpansionType::BXT_Invalid;
};

/**
 * A role in the AI's ability loadout (recon, light strike, barrage...). At the start of a match the AI draws one
 * candidate per slot it gets; the slot then says from when and where that ability may be used.
 */
USTRUCT(BlueprintType)
struct FSkirmishAbilitySlot
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Slot")
	FName SlotName;

	// Easier difficulties get fewer slots: a slot is only filled from this difficulty on.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Slot")
	ERTSGameDifficulty MinimumDifficulty = ERTSGameDifficulty::NewToRTS;

	// Game minutes into the match before the slot's ability may be used, times the difficulty's TimeMultiplier.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Slot", meta = (ClampMin = "0.0"))
	float UnlockMinutes = 10.f;

	// Building the AI must have before the slot's ability may fly; Invalid = none.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Slot")
	EBuildingExpansionType RequiredBuilding = EBuildingExpansionType::BXT_Invalid;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Targets")
	bool bMayHitDefensive = true;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Targets")
	bool bMayHitField = true;

	// Also needs the difficulty to allow base targets (FSkirmishAbilityDifficultyTiming::BaseTargetsFromMinutes).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Targets")
	bool bMayHitBase = false;

	// Recon is no strike: it ignores the gap between abilities and may look into a hostile base at any time.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Targets")
	bool bIsStrike = true;

	// Game seconds before this slot's ability is sent again, on top of its cooldown: keeps recon from circling the
	// player's base at every cooldown. 0 = whenever the cooldown ends.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Slot", meta = (ClampMin = "0"))
	float MinSecondsBetweenUses = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Slot")
	TArray<FSkirmishAbilityCandidate> Candidates;
};

/** Timing of the abilities on one difficulty. */
USTRUCT(BlueprintType)
struct FSkirmishAbilityDifficultyTiming
{
	GENERATED_BODY()

	// Scales every slot's UnlockMinutes; lower = earlier.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Timing", meta = (ClampMin = "0.05"))
	float TimeMultiplier = 1.f;

	// Scales every ability's own cooldown; higher = rarer.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Timing", meta = (ClampMin = "0.1"))
	float CooldownMultiplier = 1.f;

	// Game seconds between two strikes of this AI, whatever their slots.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Timing", meta = (ClampMin = "0.0"))
	float MinSecondsBetweenStrikes = 90.f;

	// Game minutes after which strikes may hit a hostile base (slots that allow it); negative = never.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Timing")
	float BaseTargetsFromMinutes = -1.f;
};

/** Everything that decides which abilities a skirmish AI gets and when and where it may use them. */
USTRUCT(BlueprintType)
struct FSkirmishAbilityLoadoutTuning
{
	GENERATED_BODY()

	FSkirmishAbilityLoadoutTuning();

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Slots")
	TArray<FSkirmishAbilitySlot> Slots;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Difficulty", DisplayName = "New To RTS")
	FSkirmishAbilityDifficultyTiming NewToRTS;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Difficulty")
	FSkirmishAbilityDifficultyTiming Normal;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Difficulty")
	FSkirmishAbilityDifficultyTiming Hard;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Difficulty")
	FSkirmishAbilityDifficultyTiming Brutal;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Difficulty")
	FSkirmishAbilityDifficultyTiming Ironman;

	// With several AIs: game seconds between strikes of different AIs, so they do not all strike at once.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Targets", meta = (ClampMin = "0.0"))
	float SharedStrikeGapSeconds = 60.f;

	// A target this close (cm) to a hostile structure is a base target.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Targets", meta = (ClampMin = "0.0"))
	float BaseRadius = 4000.f;

	// A target this close (cm) to a structure of the AI is a defensive target (when it is no base target).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Targets", meta = (ClampMin = "0.0"))
	float DefensiveRadius = 4500.f;

	const FSkirmishAbilityDifficultyTiming& GetTiming(ERTSGameDifficulty Difficulty) const;

	/** @return The slots and timings this code ships with. */
	static TArray<FSkirmishAbilitySlot> MakeDefaultSlots();
};

/**
 * @brief Optional asset (DA_SkirmishAbilityLoadouts) for the skirmish AI's global ability loadout. Without it the code
 * defaults apply.
 */
UCLASS(BlueprintType)
class USkirmishAbilityLoadoutSettings : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	// Puts the code defaults back into this asset.
	UFUNCTION(CallInEditor, Category = "Loadout")
	void ResetToDefaults();

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Loadout", meta = (ShowOnlyInnerProperties))
	FSkirmishAbilityLoadoutTuning Tuning;
};
