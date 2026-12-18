// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/StreamableManager.h"
#include "Subsystems/WorldSubsystem.h"
#include "RTS_Survival/Enemy/FreezeStrike/FreezeStrikeRules.h"

#include "FreezeStrikeSubsystem.generated.h"

class AActor;
class ABuildingExpansion;
class UGameUnitManager;
struct FRadixiteNukeVisuals;

/** Who fires one strike and what it reaches. */
struct FFreezeStrikeOrder
{
	FFreezeStrikeOrder();

	// The strike hits everything hostile to this player; the Soviet AI of a campaign mission by default.
	int32 FiringPlayer;

	// Structures in the strike are hit too: defenses stop firing and every structure loses health. Off for the
	// strikes of a mission, on for the Cold Mortar a skirmish AI built.
	bool bAffectsStructures = false;
};

/**
 * @brief Fires the Soviet freeze strike ("Cold Mortar") in missions fought on frozen ground. At mission start it reads
 * FreezeStrikeCount from the world mission context; above 0 it polls a schedule and aims each strike at a cluster of
 * player units: a warning ring, a falling frost shell, then vehicles in the area freeze in place and soldiers are hurt.
 * With a count of 0, or a mission not launched from the world map, it starts no timer and does nothing.
 * The strike itself is an ARadixiteNuke without damage (the V2 rocket's actor) dressed with the frost visuals of
 * UFreezeStrikeSettings; this class adds the freeze and the infantry damage when the shell lands.
 */
UCLASS()
class UFreezeStrikeSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()
public:
	void NetCopy_Freeze(const FVector& GroundZero, uint8 Player);
	void LoadStrikeLook(const FVector& GroundZero, const FFreezeStrikeOrder& Order);
public:
	static UFreezeStrikeSubsystem* Get(const UObject* WorldContextObject);

	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;

	/**
	 * @brief Starts one strike now: warning ring first, effect after the warning time. Does not count against the
	 * mission's strikes; the schedule does its own counting.
	 * @param TargetLocation Where to aim; dropped onto the landscape.
	 * @param Order Who fires and whether structures are hit; the mission's strike by default.
	 * @return false when there is no world to fire in.
	 */
	bool FireStrikeAt(const FVector& TargetLocation, const FFreezeStrikeOrder& Order = FFreezeStrikeOrder());

	/**
	 * @brief Target of a Cold Mortar standing in a skirmish base: the group of hostile structures one strike covers
	 * best, defenses before other buildings, a group it hit lately after the rest.
	 * @param FiringPlayer Owner of the mortar.
	 * @param RecentTargets Where its last strikes landed.
	 * @param OutTargetLocation Centre of the picked group.
	 * @return false when no hostile structure stands.
	 */
	bool TryPickStructureTarget(int32 FiringPlayer, const TArray<FVector>& RecentTargets,
	                            FVector& OutTargetLocation) const;

	/**
	 * @brief Target among the units hostile to a player, for a mortar that found no structure to aim at.
	 * @param FiringPlayer Owner of the mortar.
	 * @param OutTargetLocation Centre of the biggest group of units.
	 * @return false when there is no unit to aim at.
	 */
	bool TryPickUnitTarget(int32 FiringPlayer, FVector& OutTargetLocation) const;

	/**
	 * @brief One strike without the world map, for looking at it on any mission map: aimed at the biggest group of
	 * player units, else the player's HQ, else the camera. Reached by the non-shipping switch and console command.
	 * @return false when nothing could be aimed at.
	 */
	bool FireDebugStrike();

	/**
	 * @brief A Cold Mortar stands on this map (the attack on a relay): it replaces the mission's counted strikes and
	 * fires on its own, faster beat until it is destroyed.
	 * @param ColdMortar The mortar; the strikes stop when it is no longer alive.
	 */
	void StartColdMortarBattery(AActor* ColdMortar);

	bool GetIsColdMortarBatteryActive() const { return bM_IsColdMortarBattery; }

	int32 GetStrikesAllowed() const { return M_Schedule.StrikesAllowed; }
	int32 GetStrikesFired() const { return M_Schedule.StrikesFired; }

private:
	FFreezeStrikeScheduleState M_Schedule;

	FTimerHandle M_ScheduleTimerHandle;

	// The Cold Mortar standing on the map; only set in battery mode.
	TWeakObjectPtr<AActor> M_ColdMortar;

	bool bM_IsColdMortarBattery = false;

	// Keeps the async loads of the strike assets alive until their callbacks spawned the strike.
	TArray<TSharedPtr<FStreamableHandle>> M_LoadHandles;

	void OnWorldBeginPlay_StartMissionSchedule(UWorld& InWorld);
	void OnWorldBeginPlay_ScheduleDebugStrike(UWorld& InWorld);

	/**
	 * @brief The one place that reads the mission context (FreezeStrikeCount, OperationSeed).
	 * @param InWorld The world that is starting.
	 * @param OutSeed Seed for the strike times.
	 * @return Strikes this level may fire; 0 outside a campaign operation on frozen ground.
	 */
	int32 GetMissionStrikesAllowed(const UWorld& InWorld, int32& OutSeed) const;

	/** @return The strike spacing of the running mode: the mission's counted strikes or the mortar on the map. */
	FFreezeStrikeScheduleTuning GetScheduleTuning() const;

	void TickSchedule();
	void StopSchedule();

	/**
	 * @brief Finds the cluster of player units to aim at.
	 * @param bIgnoreClusterLimits Debug: any group counts and the HQ safe zone is off.
	 * @param FiringPlayer Units hostile to this player are aimed at.
	 * @param OutTargetLocation Centre of the cluster.
	 * @return false when there is no unit manager or no cluster worth a strike.
	 */
	bool TryPickTarget(const bool bIgnoreClusterLimits, int32 FiringPlayer, FVector& OutTargetLocation) const;
	void CollectTargetCandidates(const UGameUnitManager& GameUnitManager, int32 FiringPlayer,
	                             TArray<FFreezeStrikeTargetCandidate>& OutCandidates) const;
	void CollectStructureCandidates(int32 FiringPlayer, TArray<FFreezeStrikeTargetCandidate>& OutCandidates) const;
	bool TryGetDebugFallbackTarget(FVector& OutTargetLocation) const;

	void OnStrikeAssetsLoaded(const FVector& GroundZero, const FRadixiteNukeVisuals& Visuals,
	                          const FFreezeStrikeOrder& Order);
	void ScheduleStrikeEffect(const FVector& GroundZero, const FFreezeStrikeOrder& Order);
	void ApplyStrikeEffect(const FVector& GroundZero, const FFreezeStrikeOrder& Order) const;
	void FreezeVehiclesInStrike(const UGameUnitManager& GameUnitManager, const FVector& GroundZero,
	                            int32 FiringPlayer) const;
	void DamageSoldiersInStrike(const UGameUnitManager& GameUnitManager, const FVector& GroundZero,
	                            int32 FiringPlayer) const;

	/** Structures hostile to the firing player inside the strike: their guns fall silent and they lose health. */
	void AffectStructuresInStrike(const FVector& GroundZero, int32 FiringPlayer) const;
	bool AffectStructuresInStrike_FreezeDefense(ABuildingExpansion& Defense) const;
	bool AffectStructuresInStrike_Damage(ABuildingExpansion& Structure, const FVector& GroundZero,
	                                     int32 FiringPlayer) const;

	// The firing AI's controller; the player's controller on a debug map without an enemy AI. Null = no damage.
	AActor* GetDamageCauser(int32 FiringPlayer) const;

	void PlayWarningVoiceLine() const;
};
