// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "HarvesterCargoDumpTestSubsystem.generated.h"

class ACPPResourceMaster;
class UHarvester;
class UResourceComponent;

UENUM()
enum class EHarvesterCargoDumpTestPhase : uint8
{
	Inactive,
	WaitingForStart,
	WaitingForHarvester,
	// The harvester has metal on board, metal storage is full, and it was ordered onto a radixite field.
	WaitingForDump,
	// The pack is down; the harvester must be on its way to the radixite field.
	WaitingForMoveToNewField,
	// The harvester was ordered onto the metal pack: it must mine it like a field.
	WaitingForPackHarvest
};

/**
 * @brief Map test of the harvester cargo dump, started with -HarvesterCargoDumpValidate (default map RTS_ToCopySmall).
 * Fills the player's metal storage, gives a player Pz harvester metal cargo and orders it onto a radixite field: the
 * metal must land in a harvestable pack holding exactly the cargo while the harvester goes on. Also checks the field
 * bonus (radixite x3, metal x2) and the missing amount in "Not Enough" messages. Logs RTS_CARGO_DUMP_TEST ... RESULT.
 */
UCLASS()
class RTS_SURVIVAL_API UHarvesterCargoDumpTestSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	// The map starts paused, waiting for the player to start; the test starts and unpauses it from Tick.
	virtual bool IsTickableWhenPaused() const override { return true; }
	virtual bool IsTickableInEditor() const override { return false; }

private:
	void TickWaitingForStart();
	void TickWaitingForHarvester();
	void TickWaitingForDump();
	void TickWaitingForMoveToNewField();
	void TickWaitingForPackHarvest();
	/** @brief Fills radixite storage and orders the harvester onto the metal pack (its radixite must be dumped). */
	void OrderHarvesterOntoPack();
	/** @brief Spawns a metal ore field (none on the test map) and checks its amount carries the x2 bonus. */
	void CheckMetalFieldBonus();
	/** @brief Spawns every radixite and metal resource Blueprint in a row away from the test area. */
	void SpawnEveryFieldClass(const FVector& FieldLocation);
	/**
	 * @brief A frame or more after the spawn: each class must hold its Blueprint amount times the bonus, and no
	 * Blueprint BeginPlay may overwrite the amount after the bonus. Destroys the row.
	 */
	void CheckEveryFieldClass();
	void TickExitPending();

	void CheckFieldAmountBonus();
	void CheckMissingAmountMessages();
	/** @return The amount harvested out of the pack until it is empty (must equal the dumped cargo). */
	int32 DrainPack(UResourceComponent& PackResource) const;
	UResourceComponent* FindRadixiteField() const;
	AActor* SpawnHarvester(const FVector& Location, const FVector& FacingTarget) const;
	void StartGameAndUnpause() const;
	float GetPhaseSeconds() const;
	void EnterPhase(EHarvesterCargoDumpTestPhase NewPhase);
	void Check(bool bCondition, const FString& Description, const FString& Details = FString());
	void Finish();

	EHarvesterCargoDumpTestPhase M_Phase = EHarvesterCargoDumpTestPhase::WaitingForStart;
	float M_PhaseStartSeconds = -1.f;

	UPROPERTY()
	TWeakObjectPtr<UResourceComponent> M_RadixiteField;

	UPROPERTY()
	TWeakObjectPtr<AActor> M_HarvesterActor;

	UPROPERTY()
	TWeakObjectPtr<UHarvester> M_Harvester;

	UPROPERTY()
	TWeakObjectPtr<UResourceComponent> M_MetalPack;

	UPROPERTY()
	TArray<TWeakObjectPtr<ACPPResourceMaster>> M_SpawnedFieldClasses;

	int32 M_CargoOnBoard = 0;
	// Radixite on board when the harvester was ordered onto the metal pack; with no radixite storage it is dumped too.
	int32 M_RadixiteCargoAtPackOrder = 0;
	float M_DistanceToFieldAtDump = 0.f;
	// The drive check ran; the test now waits for radixite on board, so the switch to the pack dumps a radixite pack.
	bool bM_HasCheckedDrive = false;
	int32 M_FailedCheckCount = 0;
	bool bM_IsExitPending = false;
	int32 M_ExitFramesLeft = 0;
};
