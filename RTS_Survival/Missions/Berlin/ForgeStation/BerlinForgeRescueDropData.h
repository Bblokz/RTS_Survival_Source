// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "RTS_Survival/Game/Difficulty/GameDifficulty.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilityType/EGlobalAbilityType.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"

#include "BerlinForgeRescueDropData.generated.h"

/** A number of vehicles of one type; every vehicle comes in its own aircraft. */
USTRUCT(BlueprintType)
struct FBerlinForgeRescueVehicles
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rescue Drop")
	ETankSubtype Vehicle = ETankSubtype::Tank_T34_76;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rescue Drop", meta = (ClampMin = "0", ClampMax = "12"))
	int32 Count = 1;
};

USTRUCT(BlueprintType)
struct FBerlinForgeRescueLevel
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rescue Drop")
	TArray<FBerlinForgeRescueVehicles> Vehicles;

	/** @return One entry per vehicle, in the order they are dropped. */
	TArray<ETankSubtype> GetVehicleList() const;
};

/**
 * @brief The tanks Soviet command drops around the Forge survey station when its crew calls for help: the moment the
 * first of the three counted parts is destroyed (Berlin, solo and co-op). Read by ABerlinForgeStation.
 * Berlin: DA_Berlin_ForgeStationRescueDrop; the C++ defaults are the owner's 2026-12-25 numbers.
 */
UCLASS(BlueprintType)
class UBerlinForgeRescueDropData : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UBerlinForgeRescueDropData();

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Units", DisplayName = "New To RTS")
	FBerlinForgeRescueLevel NewToRTS;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Units")
	FBerlinForgeRescueLevel Normal;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Units")
	FBerlinForgeRescueLevel Hard;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Units", DisplayName = "Brutal (+ Ironman)")
	FBerlinForgeRescueLevel Brutal;

	// Where the tanks land, in world directions from the middle of the station's parts. One tank per point in this
	// order, then round again; a point covered by a building moves to the nearest free ground.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Landing")
	TArray<FVector2D> LandingOffsets;

	// The aircraft drop ability whose aircraft carry the tanks.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Landing")
	EGlobalAbility CargoPlaneAbility = EGlobalAbility::GA_SovietT34Drop;

	// World yaw the aircraft come from, seen from the station: 0 = +X, 90 = +Y, 180 = -X, -90 = -Y.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Landing", meta = (ClampMin = "-180.0", ClampMax = "180.0"))
	float ApproachFromYaw = 180.f;

	// Seconds from the lost part to the first aircraft.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Timing", meta = (ClampMin = "0.0", Units = "s"))
	float FirstDropDelaySeconds = 2.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Timing", meta = (ClampMin = "0.0", Units = "s"))
	float SecondsBetweenDrops = 3.f;

	/** @return The level of a difficulty; Ironman uses Brutal. */
	const FBerlinForgeRescueLevel& GetLevelForDifficulty(const ERTSGameDifficulty Difficulty) const;
};
