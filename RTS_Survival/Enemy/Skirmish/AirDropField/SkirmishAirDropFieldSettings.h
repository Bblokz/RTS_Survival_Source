// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "RTS_Survival/Game/Difficulty/GameDifficulty.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilityType/EGlobalAbilityType.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"

#include "SkirmishAirDropFieldSettings.generated.h"

/** What the single aircraft of one air drop field drop brings. */
UENUM(BlueprintType)
enum class ESkirmishAirDropPackageKind : uint8
{
	// One transport flies over the pad and the squads jump (the enemy's paratrooper ability).
	Paratroopers UMETA(DisplayName = "Paratroopers"),
	// One transport hovers over the pad and lowers a single vehicle on its chains (the enemy's aircraft drop ability).
	RopeSlungVehicle UMETA(DisplayName = "Vehicle On Chains")
};

/**
 * One kind of drop the field can get. Each drop picks one package at random by Weight; a package is flown by exactly
 * one aircraft.
 */
USTRUCT(BlueprintType)
struct FSkirmishAirDropPackage
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Package")
	ESkirmishAirDropPackageKind Kind = ESkirmishAirDropPackageKind::Paratroopers;

	// Relative chance against the other packages of the same difficulty; 0 = never picked.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Package", meta = (ClampMin = "0.0"))
	float Weight = 1.f;

	// Every squad that jumps picks one of these at random.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Package",
		meta = (EditCondition = "Kind == ESkirmishAirDropPackageKind::Paratroopers", EditConditionHides))
	TArray<ESquadSubtype> SquadOptions;

	// Squads in the one aircraft.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Package",
		meta = (ClampMin = "1", ClampMax = "6", UIMin = "1", UIMax = "6",
			EditCondition = "Kind == ESkirmishAirDropPackageKind::Paratroopers", EditConditionHides))
	int32 SquadCount = 2;

	// The one vehicle on the chains is one of these, at random.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Package",
		meta = (EditCondition = "Kind == ESkirmishAirDropPackageKind::RopeSlungVehicle", EditConditionHides))
	TArray<ETankSubtype> VehicleOptions;

	/** @return False when the options of its kind hold nothing usable or its weight is 0. */
	bool GetIsUsable() const;
};

/** How often drops come to an air drop field, and what they bring, on one difficulty. */
USTRUCT(BlueprintType)
struct FSkirmishAirDropDifficultySettings
{
	GENERATED_BODY()

	// Off: fields never get drops on this difficulty.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Drops")
	bool bEnabled = true;

	// Seconds from the moment the field finished building to its first drop.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Drops", meta = (ClampMin = "0.0"))
	float FirstDropDelaySeconds = 120.f;

	// Seconds from one drop's take-off to the next one's. The next drop never starts while the previous aircraft is
	// still on its way or over the pad.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Drops", meta = (ClampMin = "10.0"))
	float DropIntervalSeconds = 180.f;

	// Up to this many seconds are added at random to every interval, so several fields do not drop in step.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Drops", meta = (ClampMin = "0.0"))
	float IntervalJitterSeconds = 20.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Drops")
	TArray<FSkirmishAirDropPackage> Packages;
};

/**
 * @brief Tuning of the Soviet air drop field (BTX_RusAirDropField): per difficulty how often a single aircraft drops
 * units on the field's pad and what it may bring (paratroopers or one vehicle on chains). Read by
 * UAirDropFieldComponent on the field's Blueprint; the skirmish AI builds the field, maps may place it too.
 */
UCLASS(BlueprintType)
class RTS_SURVIVAL_API USkirmishAirDropFieldSettings : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	USkirmishAirDropFieldSettings();

	const FSkirmishAirDropDifficultySettings& GetForDifficulty(const ERTSGameDifficulty Difficulty) const;

	/**
	 * @brief Picks one usable package of the difficulty by weight.
	 * @return Null when the difficulty has no usable package.
	 */
	const FSkirmishAirDropPackage* PickPackage(const ERTSGameDifficulty Difficulty) const;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Difficulty", DisplayName = "New To RTS")
	FSkirmishAirDropDifficultySettings NewToRTS;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Difficulty")
	FSkirmishAirDropDifficultySettings Normal;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Difficulty")
	FSkirmishAirDropDifficultySettings Hard;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Difficulty")
	FSkirmishAirDropDifficultySettings Brutal;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Difficulty")
	FSkirmishAirDropDifficultySettings Ironman;

	// Aircraft drop ability (from the global ability data asset) whose transport carries the vehicle on chains.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Aircraft")
	EGlobalAbility CargoPlaneAbility = EGlobalAbility::GA_SovietT34Drop;

	// Paratrooper ability (from the global ability data asset) whose transport carries the squads.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Aircraft")
	EGlobalAbility ParachuteAbility = EGlobalAbility::GA_SovietParatroopers;

	// The announcer warns the hostile human of each drop, as when the enemy AI uses the same ability.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Aircraft")
	bool bWarnPlayer = true;

	// Units still standing on the pad this many seconds after they landed, without orders, walk or drive off it so
	// the next drop has room.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Pad", meta = (ClampMin = "0.0"))
	float ClearPadAfterSeconds = 4.f;
};
