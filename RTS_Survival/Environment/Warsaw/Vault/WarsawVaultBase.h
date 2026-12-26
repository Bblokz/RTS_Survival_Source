// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Environment/EnvironmentActor/EnvironmentActor.h"
#include "RTS_Survival/Environment/Warsaw/Vault/WarsawVaultTypes.h"
#include "WarsawVaultBase.generated.h"

/** @brief Plinth, seed store, elevator and gallery of the seed vault: stands, stops shots, cuts the navigation, never breaks. */
UCLASS()
class RTS_SURVIVAL_API AWarsawVaultBase : public AEnvironmentActor
{
	GENERATED_BODY()

public:
	AWarsawVaultBase(const FObjectInitializer& ObjectInitializer);

protected:
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Vault")
	TObjectPtr<USceneComponent> VaultRoot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Vault")
	TObjectPtr<UStaticMeshComponent> VaultMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Vault")
	TArray<TObjectPtr<UBoxComponent>> NavBoxes;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Vault")
	TObjectPtr<UStaticMesh> VaultAsset;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Vault")
	TArray<FWarsawNavBlock> NavBlocks;
};
