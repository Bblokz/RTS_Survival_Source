// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "PDHuskGrowthComponent.generated.h"

class UMaterialInterface;
class UMeshComponent;
class USceneComponent;
class USkeletalMesh;
class USkeletalMeshComponent;

/**
 * @brief Makes a tank a husk: what grew through its hull and its turret, and its paint gone green. The tank drives, fights
 * and is hit as before. The growth goes when the wreck appears.
 * @note Setup in Blueprint: on a child of a tank Blueprint, with HullGrowth, TurretGrowth and HuskArmor. Set the crew escape
 * override of the tank to None as well: nobody lives in there.
 */
UCLASS(ClassGroup = (RTS), meta = (BlueprintSpawnableComponent))
class RTS_SURVIVAL_API UPDHuskGrowthComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	/** @return How many pieces of growth it wears now. */
	int32 GetNumPieces() const;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// Modelled around the origin of the hull mesh.
	UPROPERTY(EditDefaultsOnly, Category = "Purple Death")
	TObjectPtr<USkeletalMesh> HullGrowth;

	// Modelled around the origin of the turret mesh.
	UPROPERTY(EditDefaultsOnly, Category = "Purple Death")
	TObjectPtr<USkeletalMesh> TurretGrowth;

	UPROPERTY(EditDefaultsOnly, Category = "Purple Death")
	TObjectPtr<UMaterialInterface> HuskArmor;

private:
	UPROPERTY()
	TArray<TObjectPtr<USkeletalMeshComponent>> M_Pieces;

	void Grow(USkeletalMesh* Growth, UMeshComponent* Host, FName PieceName);
	void PaintArmor(const TArray<UMeshComponent*>& Meshes) const;
	void RemoveGrowth();
};
