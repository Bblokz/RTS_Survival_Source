// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Environment/EnvironmentActor/EnvironmentActor.h"
#include "RTS_Survival/Environment/Warsaw/Vault/WarsawVaultTypes.h"
#include "RTS_Survival/Missions/Warsaw/State/WarsawStateful.h"
#include "WarsawWeighStation.generated.h"

/** @brief The states of WAR_Weigh in the build contract. */
UENUM(BlueprintType)
enum class EWarsawWeighState : uint8
{
	Harvest = 0,
	Captured = 1,
	NextSouthRoad = 2,
	NextRiverRoad = 3
};

/**
 * @brief The Directorate's weigh station. Once captured, a semaphore arm and the lamps on its road board show which road
 * the next grain convoy takes. The mission calls SetWarsawState on every machine.
 */
UCLASS()
class RTS_SURVIVAL_API AWarsawWeighStation : public AEnvironmentActor, public IWarsawStateful
{
	GENERATED_BODY()

public:
	AWarsawWeighStation(const FObjectInitializer& ObjectInitializer);

	virtual void SetWarsawState_Implementation(int32 State, bool bInstant) override;
	virtual int32 GetWarsawState_Implementation() const override { return static_cast<int32>(M_State); }

	// Barrier and arms have reached their place; tests read it.
	UFUNCTION(BlueprintPure, Category = "Warsaw|Weigh Station")
	bool GetIsAtRest() const { return bM_IsAtRest; }

	virtual void Tick(float DeltaTime) override;

protected:
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Weigh Station")
	TObjectPtr<USceneComponent> StationRoot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Weigh Station")
	TObjectPtr<UStaticMeshComponent> BaseMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Weigh Station")
	TObjectPtr<UStaticMeshComponent> HarvestMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Weigh Station")
	TObjectPtr<UStaticMeshComponent> CapturedMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Weigh Station")
	TObjectPtr<UStaticMeshComponent> BarrierMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Weigh Station")
	TObjectPtr<UStaticMeshComponent> SouthArmMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Weigh Station")
	TObjectPtr<UStaticMeshComponent> RiverArmMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Weigh Station")
	TObjectPtr<UStaticMeshComponent> SouthLampsMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Weigh Station")
	TObjectPtr<UStaticMeshComponent> RiverLampsMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Weigh Station")
	TArray<TObjectPtr<UBoxComponent>> NavBoxes;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weigh Station|Meshes")
	TObjectPtr<UStaticMesh> BaseAsset;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weigh Station|Meshes")
	TObjectPtr<UStaticMesh> HarvestAsset;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weigh Station|Meshes")
	TObjectPtr<UStaticMesh> CapturedAsset;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weigh Station|Meshes")
	TObjectPtr<UStaticMesh> BarrierAsset;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weigh Station|Meshes")
	TObjectPtr<UStaticMesh> ArmAsset;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weigh Station|Meshes")
	TObjectPtr<UStaticMesh> SouthLampsAsset;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weigh Station|Meshes")
	TObjectPtr<UStaticMesh> RiverLampsAsset;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weigh Station|Layout")
	FVector BarrierHinge = FVector::ZeroVector;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weigh Station|Layout")
	FVector SouthArmPivot = FVector::ZeroVector;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weigh Station|Layout")
	FVector RiverArmPivot = FVector::ZeroVector;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weigh Station|Layout")
	TArray<FWarsawNavBlock> NavBlocks;

	// Relay clank when an arm or the barrier starts to move.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weigh Station|Effects")
	FWarsawPropEffect SwitchEffect;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weigh Station|Effects")
	TObjectPtr<USoundAttenuation> SwitchAttenuation;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weigh Station|Effects")
	TObjectPtr<USoundConcurrency> SwitchConcurrency;

private:
	void ApplyMeshes();
	void ShowMarks();
	void ShowLamps();
	void SnapToTargets();
	void PoseMovingParts();

	float GetBarrierTarget() const;
	float GetSouthArmTarget() const;
	float GetRiverArmTarget() const;

	EWarsawWeighState M_State = EWarsawWeighState::Harvest;
	// Degrees above (positive) or below the horizontal.
	float M_BarrierAngle = 0.f;
	float M_SouthArmAngle = 0.f;
	float M_RiverArmAngle = 0.f;
	bool bM_IsAtRest = true;
};
