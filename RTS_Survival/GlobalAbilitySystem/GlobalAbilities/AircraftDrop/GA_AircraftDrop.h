// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/GlobalAbility.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingOptions/TrainingOptions.h"
#include "RTS_Survival/Units/Aircraft/AircraftMaster/AircraftDropTypes.h"
#include "GA_AircraftDrop.generated.h"

class AAircraftMaster;
class ATankMaster;
class UGA_AircraftDrop;

// A vehicle (released on the ground) or a squad (spawned at the landed aircraft) of one of this ability's drops.
DECLARE_MULTICAST_DELEGATE_TwoParams(FOnAircraftDropUnitReleased, UGA_AircraftDrop* /*Ability*/, AActor* /*Unit*/);
class USoundAttenuation;
class USoundBase;
class USoundConcurrency;
struct FStreamableHandle;

USTRUCT(BlueprintType)
struct FAircraftDropTankWithOffset
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	ETankSubtype TankSubtype = ETankSubtype::Tank_None;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	float TankAttachZOffset = -250.0f;

	// Spawns exactly this class, for a drop that promises one variant whatever the player picked for TankSubtype.
	// Leave empty to spawn what TankSubtype maps to. TankSubtype still has to be set: it says the entry is in use.
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	TSoftClassPtr<ATankMaster> TankClassOverride;
};

USTRUCT(BlueprintType)
struct FAircraftDropGlobalAbilitySettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	TSoftClassPtr<AAircraftMaster> AircraftClass;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	TArray<FAircraftDropTankWithOffset> TanksWithOffsets;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	TArray<ESquadSubtype> SquadSubtypes;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (ClampMin = "1"))
	int32 AmountInfantryPerAircraft = 3;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (ClampMin = "0.0"))
	float HowLongStayLanded = 5.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (ClampMin = "0.0"))
	float HowLongStayLandedTankDrop = 2.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (ClampMin = "0.0"))
	float RadiusSpawnSquads = 600.0f;

	// Landed squad drops only: the squads appear one after another at the aircraft's cargo door (mesh socket
	// "CargoDoor") and walk out to their spot on the RadiusSpawnSquads circle. Off: they appear on the circle.
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	bool bSquadsWalkOutOfCargoDoor = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (ClampMin = "0.0"))
	float BetweenAircraftRectangleOffset = 1000.0f;

	// Vehicles hang on ropes far below the aircraft (AircraftRopeSling::DefaultHangDistance) and are lowered to the
	// ground while it hovers, instead of riding just under it to a landing. TankAttachZOffset is ignored then.
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	bool bRopeSlungTanks = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	TObjectPtr<USoundBase> DropOffSound = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	TObjectPtr<USoundAttenuation> DropOffSoundAttenuation = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	TObjectPtr<USoundConcurrency> DropOffSoundConcurrency = nullptr;
};

/**
 * @brief Designer ability for dropping tanks and infantry squads from temporary aircraft.
 */
UCLASS(BlueprintType, Blueprintable, EditInlineNew, DefaultToInstanced)
class UGA_AircraftDrop : public UGlobalAbility
{
	GENERATED_BODY()

public:
	virtual void ExecuteAbilityAtLocation(const FVector& TargetLocation) override;
	virtual void BeginDestroy() override;

	/**
	 * @brief Calls off what has not reached the ground yet: aircraft still to spawn never come and flying ones turn
	 * back with their cargo. Payload already on the ground stays.
	 * @return True when an aircraft already released (or is releasing) its payload.
	 */
	bool AbortUndeliveredDrop();

	/**
	 * @brief Replaces what a copy of this ability drops (placed mission air drops); the aircraft, landing times,
	 * squad spread and sounds stay the template's. Never call it on the data asset template itself.
	 * @param TankSubtypes One aircraft per vehicle; each uses the attach offset of the template's first tank entry.
	 * @param SquadSubtypes AmountInfantryPerAircraft squads share one aircraft.
	 */
	void SetDropPayload(const TArray<ETankSubtype>& TankSubtypes, const TArray<ESquadSubtype>& SquadSubtypes);

	/**
	 * @brief On a copy, after SetDropPayload: vehicle i spawns exactly ClassOverrides[i] instead of what its subtype
	 * maps to for the player (a promised variant). Missing or null entries keep the subtype's class.
	 */
	void SetDropPayloadClassOverrides(const TArray<TSoftClassPtr<ATankMaster>>& ClassOverrides);

	/** @brief On a copy: vehicles hang on ropes and are lowered while the aircraft hovers (see bRopeSlungTanks). */
	const FAircraftDropGlobalAbilitySettings& GetAircraftDropSettings() const { return M_AircraftDropSettings; }
	void SetRopeSlungTanks(const bool bRopeSlung) { M_AircraftDropSettings.bRopeSlungTanks = bRopeSlung; }

	/**
	 * @brief On a copy: false keeps the dropped units out of the enemy AI's direct control, for a mission that
	 * orders them itself through OnUnitReleased. Default true.
	 */
	void SetHandPayloadToEnemyAI(const bool bHandToEnemyAI) { bM_HandPayloadToEnemyAI = bHandToEnemyAI; }

	/**
	 * @brief On a copy (mission drops into a base): every aircraft, the first one included, sets down at least this
	 * far from any building (FBuildingFreeDropSpots). 0, the default, keeps the plain navmesh formation.
	 */
	void SetBuildingClearanceRadius(const float ClearanceRadius) { M_BuildingClearanceRadius = ClearanceRadius; }

	/**
	 * @brief On a copy (mission drops that must keep clear of an area, such as the player's base): every aircraft
	 * comes in from the map edge on this bearing from its own landing point, flies a straight line to it and leaves
	 * the same way, instead of using a random point on the owner's aircraft edge for both legs.
	 * @param ApproachFromYaw World yaw in degrees of the direction the aircraft come from, seen from the landing point
	 * (0 = from +X, 90 = from +Y, 180 = from -X, -90 = from -Y).
	 */
	void SetFixedApproachFromYaw(const float ApproachFromYaw);

	// Every vehicle and squad this ability's aircraft deliver, as each is released.
	FOnAircraftDropUnitReleased OnUnitReleased;

private:
	bool bM_HandPayloadToEnemyAI = true;

	// Set by AbortUndeliveredDrop until the next execution.
	bool bM_IsDropAborted = false;

	// Every aircraft spawned, for AbortUndeliveredDrop; dead entries are skipped.
	TArray<TWeakObjectPtr<AAircraftMaster>> M_SpawnedAircraft;

	// > 0: execute locations keep this 2D distance from buildings (set on mission copies only).
	float M_BuildingClearanceRadius = 0.f;

	// Set on mission copies only: unit vector from a landing point towards the edge the aircraft come from and leave
	// to. Unset: the random edge spawn and retreat of the ability manager.
	TOptional<FVector> M_FixedApproachFromDirection;

	/**
	 * @brief The fixed-approach edge point of one aircraft: on the approach bearing from its landing point, past the
	 * map edge, at the manager's aircraft height; later aircraft of the drop sit AircraftDropSpacing apart sideways.
	 */
	FVector BuildFixedApproachEdgeLocation(const FVector& ExecuteLocation, int32 AircraftIndex) const;
	/** @brief With a fixed approach the aircraft spawns facing its landing point, so its first turn is not over the map. */
	void FaceFixedApproachLandingPoint(AAircraftMaster* Aircraft, const FVector& ExecuteLocation) const;

	void BindAircraftReleaseEvents(AAircraftMaster* Aircraft);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (AllowPrivateAccess = "true"))
	FAircraftDropGlobalAbilitySettings M_AircraftDropSettings;

	// One per execution whose aircraft class is still loading; executions can overlap (enemy AI, missions, short
	// cooldowns), so the ability ends only when no load is pending and no aircraft of any execution is left.
	TArray<TSharedPtr<FStreamableHandle>> M_AircraftClassLoadHandles;
	int32 M_PendingAircraftClassLoads = 0;

	// Aircraft of every running execution; never reset by a new execution.
	UPROPERTY(Transient)
	int32 M_ActiveAircraftCount = 0;

	void OnAircraftClassLoaded(TSoftClassPtr<AAircraftMaster> AircraftClassToLoad, FVector TargetLocation);
	void SpawnTankDropAircraft(
		UClass* AircraftClass,
		const FVector& ExecuteLocation,
		const FAircraftDropTankWithOffset& TankWithOffset,
		int32 AircraftIndex);
	void SpawnSquadDropAircraft(
		UClass* AircraftClass,
		const FVector& ExecuteLocation,
		const TArray<ESquadSubtype>& Squads,
		int32 AircraftIndex);
	FAircraftDropRequest BuildBaseDropRequest(
		const FVector& TargetLocation,
		EAircraftDropPayloadType PayloadType,
		int32 AircraftIndex) const;
	FVector BuildAircraftSpawnLocation(const FVector& TargetLocation, int32 AircraftIndex) const;
	/**
	 * @brief Keeps multi-aircraft drops from stacking while preserving the first requested landing point.
	 * @param TargetLocation Exact designer/player execute point used by the first aircraft.
	 * @param AircraftIndex Spawn order of the aircraft in this drop request.
	 * @param UsedExecuteLocations Locations already reserved by earlier aircraft in this drop.
	 * @return TargetLocation for the first aircraft, otherwise the first projected unique formation location.
	 */
	FVector BuildAircraftExecuteLocation(
		const FVector& TargetLocation,
		int32 AircraftIndex,
		TArray<FVector>& UsedExecuteLocations) const;
	/**
	 * @brief BuildAircraftExecuteLocation with M_BuildingClearanceRadius: the target and the formation slots are used
	 * only when clear of buildings, then rings around the target are searched.
	 * @param TargetLocation The drop's anchor.
	 * @param AircraftIndex Spawn order of the aircraft in this drop request.
	 * @param UsedExecuteLocations Locations already reserved by earlier aircraft in this drop.
	 * @return The first unused spot clear of buildings; TargetLocation when none was found (reported).
	 */
	FVector BuildBuildingFreeExecuteLocation(
		const FVector& TargetLocation,
		int32 AircraftIndex,
		TArray<FVector>& UsedExecuteLocations) const;
	FVector BuildAircraftRectangleFormationLocation(const FVector& TargetLocation, int32 FormationIndex) const;
	bool GetIsExecuteLocationAlreadyUsed(const FVector& ExecuteLocation, const TArray<FVector>& UsedExecuteLocations) const;

	UFUNCTION()
	void OnSpawnedAircraftDestroyed(AActor* DestroyedActor);
	void BroadcastDropFinishedIfNeeded();
};
