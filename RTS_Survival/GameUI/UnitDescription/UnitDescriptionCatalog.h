// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Fonts/SlateFontInfo.h"
// UnitAbilityEntry.h needs it and does not include it.
#include "GameFramework/DamageType.h"
#include "RTS_Survival/UnitData/UnitAbilityEntry.h"

#include "UnitDescriptionCatalog.generated.h"

class UDataTable;
class UTacticalIconCatalog;
class UTexture2D;
struct FTrainingOption;
enum class EBuildingExpansionType : uint8;

/** One weapon type of a unit, as measured on a spawned unit: what its shells do after every Blueprint change. */
USTRUCT(BlueprintType)
struct FUnitDescriptionWeapon
{
	GENERATED_BODY()

	// EWeaponName as text: the row of WeaponUI_Data.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon")
	FName WeaponRow = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon")
	int32 Count = 1;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon")
	float Damage = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon")
	float ArmorPen = 0.f;

	// Averaged over a whole magazine, reload and pauses between bursts included.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon")
	float RoundsPerMinute = 0.f;

	// The same three from the weapon table alone. The panel scales the measured values by how far the table has moved
	// since, so a balance change or a researched upgrade shows without measuring again.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon")
	float TableDamage = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon")
	float TableArmorPen = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon")
	float TableRoundsPerMinute = 0.f;
};

/** What a unit class turned out to have when it was spawned. Written by Source/Tools/UnitDescriptions. */
USTRUCT(BlueprintType)
struct FUnitDescriptionStats
{
	GENERATED_BODY()

	// Main weapon first.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stats")
	TArray<FUnitDescriptionWeapon> Weapons;

	// Everything on the unit's command card, the orders every unit shares included.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stats")
	TArray<FUnitAbilityEntry> Abilities;

	// Of one soldier for a squad.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stats")
	float Health = 0.f;

	// Thickest front plate; 0 without armor.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stats")
	float FrontArmorMm = 0.f;

	// 0 for what does not move.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stats")
	float SpeedKmh = 0.f;
};

/** One line with an icon: what a building, expansion or obstacle does. */
USTRUCT(BlueprintType)
struct FUnitDescriptionEffect
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Effect")
	TObjectPtr<UTexture2D> Icon = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Effect")
	FText Text;
};

/** The hand-written part of a description. */
USTRUCT(BlueprintType)
struct FUnitDescriptionNotes
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Notes")
	TArray<FUnitDescriptionEffect> Effects;

	// Health, armor and speed rows; off for trench weapons, obstacles and buildings that only have effects.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Notes")
	bool bShowsHealth = true;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Notes")
	bool bShowsArmorAndSpeed = true;

	// Small pictures of what can be put on this, with their caption (field trench: its four positions).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Notes")
	FText PicturesCaption;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Notes")
	TArray<TObjectPtr<UTexture2D>> Pictures;
};

/**
 * @brief Everything the unit description panels show that is not in the training or expansion tables: measured stats
 * per unit class, hand-written effect lines, icons and fonts. Generated; do not edit by hand, change
 * Source/Tools/UnitDescriptions/unit_description_notes.py and rerun fill_unit_descriptions.py (Docs/UI/UnitDescriptions.md).
 */
UCLASS(BlueprintType)
class UUnitDescriptionCatalog : public UDataAsset
{
	GENERATED_BODY()

public:
	/** @return The row name used for notes: the training option's name, or the expansion type's for expansions. */
	static FName GetNotesKey(const FTrainingOption& TrainingOption);

	/** @return The key of a unit class in the stats: the package name of its Blueprint. */
	static FName GetStatsKey(const FSoftObjectPath& UnitClassPath);

	const FUnitDescriptionStats* FindStats(const FName StatsKey) const { return Stats.Find(StatsKey); }
	const FUnitDescriptionNotes* FindNotes(const FName NotesKey) const { return Notes.Find(NotesKey); }

	/** @return The name players read, with the calibre for guns; the game's own weapon name when none was written. */
	FText GetWeaponName(const FName WeaponRow) const;

	/** @return Whether the ability is an order most units share, or one that only leads back from another ability. */
	bool GetIsCommonAbility(const FUnitAbilityEntry& Ability) const { return CommonAbilities.Contains(Ability.AbilityId); }

	// By unit class package; trench positions have no class of their own and are filed under their expansion type name.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Data")
	TMap<FName, FUnitDescriptionStats> Stats;

	// By training option name or expansion type name.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Data")
	TMap<FName, FUnitDescriptionNotes> Notes;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Data")
	TMap<FName, FText> WeaponNames;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Data")
	TSet<EAbilityID> CommonAbilities;

	// WeaponUI_Data: the icon the weapon bar shows per weapon.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Art")
	TObjectPtr<UDataTable> WeaponIconTable;

	// Buttons_DataTableb: name and icon of every ability.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Art")
	TObjectPtr<UDataTable> AbilityCardTable;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Art")
	TObjectPtr<UTacticalIconCatalog> TacticalIcons;

	// Icons of the lines the panel writes itself, from the unit tables.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Art")
	TObjectPtr<UTexture2D> EnergyIcon;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Art")
	TObjectPtr<UTexture2D> ExpansionSlotsIcon;

	// White pictograms in front of the stat rows.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Art")
	TObjectPtr<UTexture2D> DamageIcon;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Art")
	TObjectPtr<UTexture2D> PenetrationIcon;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Art")
	TObjectPtr<UTexture2D> FireRateIcon;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Art")
	TObjectPtr<UTexture2D> HealthIcon;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Art")
	TObjectPtr<UTexture2D> ArmorIcon;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Art")
	TObjectPtr<UTexture2D> SpeedIcon;

	// The weapon name above its stats.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Art")
	FSlateFontInfo HeadingFont;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Art")
	FSlateFontInfo BodyFont;
};
