// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Environment/EnvironmentActor/EnvironmentActor.h"
#include "RTS_Survival/Environment/Warsaw/Vault/WarsawVaultTypes.h"
#include "RTS_Survival/Missions/Velbert/State/VelbertStateful.h"
#include "VelbertGunPlace.generated.h"

class UPointLightComponent;

/** @brief The states of VEL_GunPlace_n in the build contract. */
UENUM(BlueprintType)
enum class EVelbertGunPlaceState : uint8
{
	Empty = 0,
	InUse = 1,
	Destroyed = 2
};

/**
 * @brief A dug place for three howitzers. The guns are units of the mission and stand on the pads, which no state blocks.
 * Walls and stores change with the state, the navigation never does.
 */
UCLASS()
class RTS_SURVIVAL_API AVelbertGunPlace : public AEnvironmentActor, public IVelbertStateful
{
	GENERATED_BODY()

public:
	AVelbertGunPlace(const FObjectInitializer& ObjectInitializer);

	// IVelbertStateful
	virtual void SetVelbertState_Implementation(int32 State, bool bInstant) override;
	virtual int32 GetVelbertState_Implementation() const override { return static_cast<int32>(M_State); }
	// ~IVelbertStateful

	/** @return Where the guns stand, in the world; the X axis looks along the barrel. */
	UFUNCTION(BlueprintPure, Category = "Velbert|Gun Place")
	TArray<FTransform> GetPadTransforms() const;

protected:
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void PostInitializeComponents() override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Velbert|Gun Place")
	TObjectPtr<USceneComponent> PlaceRoot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Velbert|Gun Place")
	TObjectPtr<UStaticMeshComponent> BaseMesh;

	// Earth banks; no collision.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Velbert|Gun Place")
	TObjectPtr<UStaticMeshComponent> BanksMesh;

	// What a hit takes away: seen while the place is empty or in use.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Velbert|Gun Place")
	TObjectPtr<UStaticMeshComponent> SoundMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Velbert|Gun Place")
	TObjectPtr<UStaticMeshComponent> EmptyMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Velbert|Gun Place")
	TObjectPtr<UStaticMeshComponent> InUseMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Velbert|Gun Place")
	TObjectPtr<UStaticMeshComponent> DestroyedMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Velbert|Gun Place")
	TObjectPtr<UPointLightComponent> StoreLamp;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Velbert|Gun Place")
	TObjectPtr<UPointLightComponent> TableLamp;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Velbert|Gun Place")
	TArray<TObjectPtr<UBoxComponent>> NavBoxes;

	// The same in every state, so that a change never rebuilds the navigation.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Velbert|Gun Place")
	TArray<FWarsawNavBlock> NavBlocks;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Velbert|Gun Place")
	TArray<FTransform> PadsInPlaceSpace;

private:
	void ApplyLook();
	void ShowState() const;

	EVelbertGunPlaceState M_State = EVelbertGunPlaceState::Empty;
};
