// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/StreamableManager.h"
#include "Subsystems/WorldSubsystem.h"
#include "RTS_Survival/Enemy/FreezeStrike/FreezeStrikeRules.h"

#include "FreezeStrikeSubsystem.generated.h"

class AActor;
class UGameUnitManager;
struct FRadixiteNukeVisuals;

/**
 * @brief Fires the Soviet freeze strike ("Cold Mortar") in missions fought on frozen ground. At mission start it reads
 * FreezeStrikeCount from the world mission context; above 0 it polls a schedule and aims each strike at a cluster of
 * player units: a warning ring, a falling frost shell, then vehicles in the area freeze in place and soldiers are hurt.
 * With a count of 0, or a mission not launched from the world map, it starts no timer and does nothing.
 * The strike itself is an ARadixiteNuke without damage (the V2 rocket's actor) dressed with the frost visuals of
 * UFreezeStrikeSettings; this class adds the freeze and the infantry damage when the shell lands.
 */
UCLASS()
class RTS_SURVIVAL_API UFreezeStrikeSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	static UFreezeStrikeSubsystem* Get(const UObject* WorldContextObject);

	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;

	/**
	 * @brief Starts one strike now: warning ring first, effect after the warning time. Does not count against the
	 * mission's strikes; the schedule does its own counting.
	 * @param TargetLocation Where to aim; dropped onto the landscape.
	 * @return false when there is no world to fire in.
	 */
	bool FireStrikeAt(const FVector& TargetLocation);

	/**
	 * @brief One strike without the world map, for looking at it on any mission map: aimed at the biggest group of
	 * player units, else the player's HQ, else the camera. Reached by the non-shipping switch and console command.
	 * @return false when nothing could be aimed at.
	 */
	bool FireDebugStrike();

	int32 GetStrikesAllowed() const { return M_Schedule.StrikesAllowed; }
	int32 GetStrikesFired() const { return M_Schedule.StrikesFired; }

private:
	FFreezeStrikeScheduleState M_Schedule;

	FTimerHandle M_ScheduleTimerHandle;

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

	void TickSchedule();
	void StopSchedule();

	/**
	 * @brief Finds the cluster of player units to aim at.
	 * @param bIgnoreClusterLimits Debug: any group counts and the HQ safe zone is off.
	 * @param OutTargetLocation Centre of the cluster.
	 * @return false when there is no unit manager or no cluster worth a strike.
	 */
	bool TryPickTarget(const bool bIgnoreClusterLimits, FVector& OutTargetLocation) const;
	void CollectTargetCandidates(const UGameUnitManager& GameUnitManager,
	                             TArray<FFreezeStrikeTargetCandidate>& OutCandidates) const;
	bool TryGetDebugFallbackTarget(FVector& OutTargetLocation) const;

	void OnStrikeAssetsLoaded(const FVector& GroundZero, const FRadixiteNukeVisuals& Visuals);
	void ScheduleStrikeEffect(const FVector& GroundZero);
	void ApplyStrikeEffect(const FVector& GroundZero) const;
	void FreezeVehiclesInStrike(const UGameUnitManager& GameUnitManager, const FVector& GroundZero) const;
	void DamageSoldiersInStrike(const UGameUnitManager& GameUnitManager, const FVector& GroundZero) const;

	// The firing AI's controller; the player's controller on a debug map without an enemy AI. Null = no damage.
	AActor* GetDamageCauser() const;

	void PlayWarningVoiceLine() const;
};
