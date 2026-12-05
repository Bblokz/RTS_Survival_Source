// Copyright (C) 2020-2026 Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "RTS_Survival/Buildings/BuildingExpansion/B4HowitzerPit/Tests/B4HowitzerCaptureRig.h"
#include "FieldKitRepairCellTestSubsystem.generated.h"

class ATankMaster;
class URadixRepairCellComponent;

UENUM()
enum class EFieldKitRepairCellTestPhase : uint8
{
	WaitingForStart,
	// Hosts are out; the kit is not researched yet, so no host may have a cell.
	BeforeResearch,
	// The kit is researched; every eligible host must get one placed cell.
	WaitingForCells,
	// Hosts were hit down to low health; the cells must wait, then repair up to the ceiling and no further.
	Repairing,
	Finished
};

/** What the test does to one host and expects from it. */
UENUM()
enum class EFieldKitRepairCellHostRole : uint8
{
	// Hit down to low health; must repair to the ceiling.
	RepairToCeiling,
	// Hit while at 80 %: above the ceiling, the cell must leave it alone.
	AboveCeiling,
	// Hit again while repairing: the repair must pause for the quiet period.
	HitDuringRepair,
	// Killed after the research: must get nothing and not break the cell's timer.
	Killed,
	// Has its own Blueprint self-repair (Pz III J Commander: Behaviour_TickRepair_SelfRepair, BP_Beh_PulseRepair),
	// which heals past the ceiling at any time. Must carry the cell, and end at or above the ceiling.
	OwnSelfRepair,
	// Not eligible: must never get a cell.
	Control
};

/** One vehicle of the Radixite Repair Cell kit test. */
USTRUCT()
struct FFieldKitRepairCellHost
{
	GENERATED_BODY()

	FString Label;
	FString ClassPath;
	EFieldKitRepairCellHostRole Role = EFieldKitRepairCellHostRole::RepairToCeiling;
	bool bSpawnedAfterResearch = false;

	UPROPERTY()
	TWeakObjectPtr<ATankMaster> Tank;

	// Health fraction right after the last hit; the cell may not add to it during the quiet period.
	float HealthFractionAfterHit = 0.f;
	float LastHitSeconds = -1.f;
	float HighestHealthFraction = 0.f;
	float ReachedCeilingSeconds = -1.f;
	bool bHealedTooEarly = false;
	bool bWasHitDuringRepair = false;
};

/**
 * @brief Map test for the Radixite Repair Cell field kit on RTS_ToCopySmall. -FieldKitRepairCellValidate spawns every
 * eligible vehicle and variant plus controls, researches the kit through the player tech manager, checks the cell on
 * every hull, hits the hosts and checks the repair timing and the 60 % ceiling. -FieldKitRepairCellDump only lists the
 * vehicle classes, subtypes and runtime meshes (for placements). -FKCapture=<folder> saves pictures. Logs
 * RTS_REPAIRCELL_TEST; not in shipping.
 */
UCLASS()
class RTS_SURVIVAL_API UFieldKitRepairCellTestSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }

private:
	EFieldKitRepairCellTestPhase M_Phase = EFieldKitRepairCellTestPhase::WaitingForStart;
	float M_PhaseStartSeconds = -1.f;
	int32 M_FailedCheckCount = 0;
	int32 M_PassedCheckCount = 0;
	FVector M_Anchor = FVector::ZeroVector;
	bool bM_IsDumpOnly = false;

	UPROPERTY()
	TArray<FFieldKitRepairCellHost> M_Hosts;

	FB4HowitzerCaptureRig M_CaptureRig;

	void Check(const bool bCondition, const FString& Description, const FString& Details = FString());
	float GetNow() const;
	void EnterPhase(EFieldKitRepairCellTestPhase NewPhase);
	void Finish();

	void TickWaitingForStart();
	void TickBeforeResearch();
	void TickWaitingForCells();
	void TickRepairing();

	void InitHostList();
	bool SpawnHost(FFieldKitRepairCellHost& Host, const int32 SlotIndex);
	void ResearchKit();
	bool GetIsEligible(const FFieldKitRepairCellHost& Host) const;

	void CheckCellAfterResearch(const FFieldKitRepairCellHost& Host);
	void CheckCellIsClean(const FFieldKitRepairCellHost& Host, const URadixRepairCellComponent& Cell);
	void CheckRepeatedStartAddsNothing(const FFieldKitRepairCellHost& Host);
	void HitHosts();
	void HitHost(FFieldKitRepairCellHost& Host, float HealthFractionBeforeHit);
	void TrackHostHealth(FFieldKitRepairCellHost& Host, float Elapsed);
	void CheckHostAfterRepair(const FFieldKitRepairCellHost& Host);

	float GetHealthFraction(const ATankMaster* Tank) const;
	TArray<URadixRepairCellComponent*> GetCells(const AActor* Tank) const;

	void DumpVehicleClasses() const;
	void DumpHostMeshes(const FFieldKitRepairCellHost& Host) const;

	bool GetGroundAt(const FVector2D& Location2D, FVector& OutGround) const;
	AActor* SpawnUnitForPlayer(const FString& ClassPath, const FTransform& Transform, uint8 OwningPlayer) const;
	void CaptureHost(const FFieldKitRepairCellHost& Host);
};
