// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "RTS_Survival/Game/Difficulty/GameDifficulty.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilityType/EGlobalAbilityType.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"

#include "SkirmishHarvesterEscortData.generated.h"

/**
 * @brief Which vehicles the Soviet skirmish AI may drop as the escort of a new harvester, per difficulty, and how the
 * escort guards it. Read by USkirmishHarvesterEscortComponent on ASkirmishEnemyController
 * (DA_SkirmishHarvesterEscorts in /Game/RTS_Survival/Blueprints/Player/EnemySkirmish).
 * Every escort picks one vehicle of its difficulty's list at random; a full list per difficulty, not added on top of
 * easier levels. Ironman uses the Brutal list.
 */
UCLASS(BlueprintType)
class RTS_SURVIVAL_API USkirmishHarvesterEscortData : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	/** @return The escort vehicle options of a difficulty; Ironman uses Brutal. */
	const TArray<ETankSubtype>& GetVehicleOptionsForDifficulty(const ERTSGameDifficulty Difficulty) const;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Escort Vehicles", DisplayName = "New To RTS")
	TArray<ETankSubtype> NewToRTS;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Escort Vehicles")
	TArray<ETankSubtype> Normal;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Escort Vehicles")
	TArray<ETankSubtype> Hard;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Escort Vehicles", DisplayName = "Brutal (+ Ironman)")
	TArray<ETankSubtype> Brutal;

	// The aircraft drop ability whose transport brings the escort (aircraft and sounds are the ability's own).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Delivery")
	EGlobalAbility CargoPlaneAbility = EGlobalAbility::GA_SovietT34Drop;

	// The transport hovers and lowers the escort on its chains (no landing strip needed beside a refinery);
	// off: it lands and unloads.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Delivery")
	bool bRopeSlungVehicle = true;

	// The announcer warns the player of every escort drop, as for the enemy AI's own drops.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Delivery")
	bool bWarnPlayer = false;

	// The escort comes down this far behind its harvester, so the transport does not lower it onto the harvester.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Delivery", meta = (ClampMin = "0.0"))
	float DropOffsetCm = 1500.f;

	// Seconds after the escort was destroyed (or its transport was lost) before the harvester gets a new one.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Delivery", meta = (ClampMin = "0.0"))
	float RedropDelaySeconds = 90.f;

	// The escort keeps this far behind and beside its harvester.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Guard", meta = (ClampMin = "200.0"))
	float FollowDistanceCm = 900.f;

	// Once the harvester moved this far from the spot the escort was last sent to, the escort follows again.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Guard", meta = (ClampMin = "100.0"))
	float RepositionDistanceCm = 700.f;

	// The escort fights enemies while it is within this distance of its harvester; further away it breaks off and
	// drives back (a plain move, it does not stop for targets on the way).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Guard", meta = (ClampMin = "500.0"))
	float LeashDistanceCm = 3500.f;
};
