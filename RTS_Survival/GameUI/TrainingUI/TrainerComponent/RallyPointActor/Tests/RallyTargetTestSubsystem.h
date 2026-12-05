// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "RallyTargetTestSubsystem.generated.h"

class ACPPController;
class ANomadicVehicle;
class ARTSRallyPointActor;
class UTrainerComponent;
enum class EAbilityID : uint8;
enum class ERallyPointAction : uint8;

UENUM()
enum class ERallyTargetTestPhase : uint8
{
	Inactive,
	WaitingForStart,
	WaitingForTrainer,
	// Rally point on a radixite crystal: a harvester, a tank and a scavenger squad are trained.
	HarvestTrained,
	// Rally point on a scavenge object: a scavenger squad is trained.
	ScavengeTrained,
	// Rally point on a capture bunker: a scavenger squad is trained and captures it.
	CaptureTrained,
	// Rally point on a weapon pickup: a scavenger squad is trained and picks it up.
	PickupTrained
};

/**
 * @brief Map test of rally points placed on targets, started with -RallyTargetValidate on a unit-test map
 * (default RTS_ToCopySmall, HQ at -RallyTargetAt=X,Y). Spawns an unpacked Ger_HQ_Truck, a radixite crystal and a
 * radixite dump, puts the HQ's rally point on them and hands freshly spawned units to the trainer as if trained there.
 * Then a capture bunker and a weapon pickup, each taken by a trained scavenger squad until the target is gone.
 * Checks: the harvester harvests and the tank and the squad that cannot harvest walk; the scavenger squad scavenges
 * (the squad's delayed spawn order); the action icon shows only while the rally point is shown; a destroyed target
 * and a plain move clear the action. Logs RTS_RALLY_TEST; not in shipping.
 */
UCLASS()
class RTS_SURVIVAL_API URallyTargetTestSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }
	virtual bool IsTickableInEditor() const override { return false; }

private:
	void TickWaitingForStart();
	void TickWaitingForTrainer();
	void TickHarvestTrained();
	void TickScavengeTrained();
	void TickCaptureTrained();
	void TickPickupTrained();
	void TickExitPending();
	/** @brief Spawns a target ahead of the HQ, puts the rally point on it and trains a scavenger squad. */
	void StartTargetPhase(const TCHAR* TargetPath, float AheadCm, ERallyPointAction Action, const TCHAR* Label);
	/** @return True once the phase is over: the squad got the order and the used-up target cleared the action. */
	bool TickTargetPhase(EAbilityID ExpectedCommand, const TCHAR* Label);
	/** @brief -RallyTargetShot: shows the rally point on the crystal and saves a viewport picture with UI. */
	void TickTakeShot();

	void SpawnHQ();
	AActor* SpawnActorOnGround(const TCHAR* ClassPath, const FVector& Location, bool bIsUnit) const;
	/** @brief Hands the unit to the trainer exactly as a finished training item would. */
	void TrainUnit(AActor* Unit) const;
	void CheckIconShownOnlyWithRallyPoint(const FString& Label);
	/** @brief Radixite gets the general harvest icon, metal its own, and the catalog has artwork for both. */
	void CheckHarvestIconPerResource(const FVector& MetalLocation);
	void LogUnitCommand(const TCHAR* Label, AActor* Unit) const;
	// Logs each soldier of the phase squad (place, speed, command, path state) to show where a slow action stalls.
	void LogPhaseSquadSoldiers(const TCHAR* Label) const;
	static uint8 GetActiveCommand(AActor* Unit);

	UTrainerComponent* GetTrainer() const;
	ARTSRallyPointActor* GetRallyPoint() const;
	void StartGameAndUnpause() const;
	ACPPController* GetController() const;
	void EnterPhase(ERallyTargetTestPhase NewPhase);
	float GetPhaseSeconds() const;
	void Check(bool bCondition, const FString& Description, const FString& Details = FString());
	void Finish();

	ERallyTargetTestPhase M_Phase = ERallyTargetTestPhase::WaitingForStart;
	float M_PhaseStartSeconds = -1.f;
	int32 M_FailedCheckCount = 0;
	bool bM_IsExitPending = false;
	int32 M_ExitFramesLeft = 0;

	TWeakObjectPtr<ANomadicVehicle> M_HQ;
	TWeakObjectPtr<AActor> M_Crystal;
	TWeakObjectPtr<AActor> M_ScavengeObject;
	TWeakObjectPtr<AActor> M_Harvester;
	TWeakObjectPtr<AActor> M_Tank;
	TWeakObjectPtr<AActor> M_HarvestPhaseSquad;
	TWeakObjectPtr<AActor> M_ScavengerSquad;
	FVector M_Anchor = FVector::ZeroVector;
	TWeakObjectPtr<AActor> M_PhaseTarget;
	TWeakObjectPtr<AActor> M_PhaseSquad;
	bool bM_PhaseOrderChecked = false;

	// Game time of the last per-soldier log of the phase squad, so the walk to the target is logged every few seconds.
	float M_LastSoldierLogSeconds = 0.f;
	TWeakObjectPtr<AActor> M_ShotCamera;
	bool bM_ShotRequested = false;
};
