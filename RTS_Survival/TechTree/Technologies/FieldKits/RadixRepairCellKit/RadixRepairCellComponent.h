// Copyright (C) 2020-2026 Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RadixRepairCellComponent.generated.h"

class UHealthComponent;
class UMeshComponent;
class URTSComponent;
class UStaticMesh;
class UStaticMeshComponent;
class UStreamableRenderAsset;

/** Where the repair cell sits on one hull mesh; the hull mesh of a vehicle is found at runtime by its asset. */
USTRUCT(BlueprintType)
struct FRadixRepairCellPlacement
{
	GENERATED_BODY()

	// Hull mesh asset (static or skeletal) as the vehicle shows it at runtime; variants with their own hull need
	// their own entry.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Radix Repair Cell")
	TSoftObjectPtr<UStreamableRenderAsset> HullMesh;

	// Cell transform in the hull mesh's own space (the mesh component's relative space).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Radix Repair Cell")
	FTransform CellTransform = FTransform::Identity;
};

/** Tuning and placement of the Radixite Repair Cell field kit; set on the kit's TEBP. */
USTRUCT(BlueprintType)
struct FRadixRepairCellSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Radix Repair Cell")
	TObjectPtr<UStaticMesh> CellMesh = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Radix Repair Cell")
	TArray<FRadixRepairCellPlacement> Placements;

	// The cell repairs the hull up to this fraction of max health and never past it.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Radix Repair Cell", meta = (ClampMin = "0", ClampMax = "1"))
	float RepairCeilingFraction = 0.6f;

	// Hull health restored per second, as a fraction of max health.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Radix Repair Cell", meta = (ClampMin = "0"))
	float RepairFractionOfMaxHealthPerSecond = 0.02f;

	// Seconds without a shot fired or a hit taken before the cell starts repairing.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Radix Repair Cell", meta = (ClampMin = "0"))
	float OutOfCombatSeconds = 10.f;
};

/**
 * @brief Added at runtime by UTE_RadixRepairCellKit to every eligible vehicle: shows the cell mesh on the hull mesh the
 * vehicle uses and, after a quiet period, repairs hull health up to a ceiling on a timer that stops when the unit dies.
 * Hull only: vehicle modules stay with CrewRepair and repair squads.
 */
UCLASS(ClassGroup = (RTS))
class URadixRepairCellComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	URadixRepairCellComponent();

	/** Shows the cell and starts the repair timer; a second call only takes the new settings. */
	void StartCell(const FRadixRepairCellSettings& Settings);

	UStaticMeshComponent* GetCellMeshComponent() const { return M_CellMesh; }

	/** @return The hull mesh component the cell hangs on; null while no placement matched. */
	UMeshComponent* GetCellHullMeshComponent() const { return M_HullMeshComponent.Get(); }

	const FRadixRepairCellSettings& GetSettings() const { return M_Settings; }

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	UPROPERTY(Transient)
	FRadixRepairCellSettings M_Settings;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> M_CellMesh;

	UPROPERTY()
	TWeakObjectPtr<UMeshComponent> M_HullMeshComponent;

	// The hull asset M_HullMeshComponent showed when the cell was placed; a variant that swaps the asset later
	// gets the cell placed again for the new mesh.
	UPROPERTY()
	TWeakObjectPtr<const UObject> M_PlacedHullAsset;

	UPROPERTY()
	TWeakObjectPtr<UHealthComponent> M_HealthComponent;

	UPROPERTY()
	TWeakObjectPtr<URTSComponent> M_RTSComponent;

	FTimerHandle M_CellTickHandle;

	// Ticks spent without a matching hull mesh; the error is reported once when the grace period ends.
	int32 M_UnplacedTickCount = 0;
	bool bM_HasReportedMissingPlacement = false;
	bool bM_IsStopped = false;

	bool GetIsValidHealthComponent() const;
	bool GetIsValidRTSComponent() const;

	bool CreateCellMesh();
	void StartCellTimer();
	void CellTick();
	bool GetIsOwnerAlive() const;
	void StopCell();

	void UpdatePlacement();
	bool GetIsPlacementCurrent() const;

	/**
	 * @brief Finds the owner's mesh component whose asset has a placement; prefers a visible one, since some
	 * variants hide the base hull and show their own.
	 * @param OutPlacement The matching placement.
	 * @return The hull mesh component, or null when none of the owner's meshes has a placement.
	 */
	UMeshComponent* FindHullMeshWithPlacement(FRadixRepairCellPlacement& OutPlacement) const;
	const FRadixRepairCellPlacement* FindPlacementForAsset(const UObject* HullAsset) const;
	void ReportMissingPlacementOnce();

	void TryRepair(float DeltaSeconds) const;
};
