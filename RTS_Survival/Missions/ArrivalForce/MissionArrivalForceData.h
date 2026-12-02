// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "RTS_Survival/Enemy/MissionPlacement/EnemyPlacementTypes.h"

#include "MissionArrivalForceData.generated.h"

enum class ERTSFaction : uint8;

/** One line of an arrival force: a vehicle or squad, how many, and which entry point they drive in from. */
USTRUCT(BlueprintType)
struct FMissionArrivalUnit
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Unit")
	FEnemyPlacementUnit Unit;

	// An exact Blueprint to spawn instead (a unit variant such as Ger_Vehicle_JagdPanzerIV70_Siege); empty spawns the
	// player's own pick for Unit.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Unit")
	TSoftClassPtr<AActor> ExactClass;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Unit", meta = (ClampMin = "1"))
	int32 Count = 1;

	// Index into EntryPoints.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Unit", meta = (ClampMin = "0"))
	int32 EntryPointIndex = 0;
};

/** Where a column comes onto the map and where it lines up by the HQ. */
USTRUCT(BlueprintType)
struct FMissionArrivalEntryPoint
{
	GENERATED_BODY()

	// z 0 = the ground under the point is traced.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Entry", meta = (MakeEditWidget = "true"))
	FVector SpawnLocation = FVector::ZeroVector;

	// The column's units line up in rows behind this point, facing along their drive.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Entry", meta = (MakeEditWidget = "true"))
	FVector GatherLocation = FVector::ZeroVector;

	// Seconds after the start before this column's first unit appears.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Entry", meta = (ClampMin = "0.0"))
	float StartDelaySeconds = 0.f;

	// On: the rows at the gather point face LineYaw instead of the drive direction, so columns that come in at an
	// angle still line up square (Berlin 2026-12-02: three columns from behind the crater face west like the HQ).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Entry")
	bool bUseLineYaw = false;

	// World yaw the line faces when bUseLineYaw is on; rows still fill backwards from the gather point.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Entry", meta = (EditCondition = "bUseLineYaw"))
	float LineYaw = 0.f;
};

/**
 * @brief A mission's opening force instead of the profile's start units (the map's RTS_PLayerStart has
 * DoNotLoadProfileUnits on): the HQ truck spawns and starts deploying at once, and per faction a list of units drives
 * in from map-edge entry points to spots round the HQ. Started by UMissionArrivalForceSubsystem::StartArrivalForce.
 * Harvesters get a harvest order on the nearest Radixite once the HQ (their drop-off) stands.
 */
UCLASS(BlueprintType)
class RTS_SURVIVAL_API UMissionArrivalForceData : public UDataAsset
{
	GENERATED_BODY()

public:
	const TArray<FMissionArrivalUnit>& GetUnitsForFaction(const ERTSFaction Faction) const;

	// Spawn the HQ truck here (when the player has none yet) and register it as the player HQ.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HQ")
	bool bSpawnHQ = true;

	// z 0 = traced.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HQ", meta = (MakeEditWidget = "true"))
	FVector HQLocation = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HQ")
	float HQYaw = 0.f;

	// The HQ starts unfolding into the base right away, so the opening cinematic shows it expanding.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HQ")
	bool bDeployHQAtOnce = true;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Columns")
	TArray<FMissionArrivalEntryPoint> EntryPoints;

	// Seconds between two units of one column.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Columns", meta = (ClampMin = "0.5"))
	float SpawnIntervalSeconds = 2.5f;

	// Units of one column appear this far left and right of the entry point in turn, so they never spawn stacked.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Columns", meta = (ClampMin = "0.0"))
	float SpawnSideOffset = 350.f;

	// Spacing of the line-up spots and how many stand side by side.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Columns", meta = (ClampMin = "300.0"))
	float SlotSpacing = 900.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Columns", meta = (ClampMin = "1"))
	int32 SlotsPerRow = 3;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Units")
	TArray<FMissionArrivalUnit> StrikeDivisionUnits;

	// Breakthrough Doctrine and every other faction.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Units")
	TArray<FMissionArrivalUnit> OtherFactionUnits;
};
