// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Environment/DestructableEnvActor/DestructableEnvActor.h"
#include "RTS_Survival/Environment/Warsaw/Vault/WarsawVaultTypes.h"
#include "RTS_Survival/Missions/Warsaw/State/WarsawStateful.h"
#include "WarsawDemolitionTarget.generated.h"

class UDecalComponent;
class UMaterialInterface;

/** @brief The states of WAR_Dump and WAR_Junction in the build contract. */
UENUM(BlueprintType)
enum class EWarsawDemolitionState : uint8
{
	Whole = 0,
	Destroyed = 1
};

/**
 * @brief A target with health that blows up in a chain and leaves its wreck: ammunition dump, rail junction, grain stacks.
 * Damage sets state 1; the mission can set the same state itself. The wreck keeps the navigation boxes of the whole target.
 */
UCLASS()
class RTS_SURVIVAL_API AWarsawDemolitionTarget : public ADestructableEnvActor, public IWarsawStateful
{
	GENERATED_BODY()

public:
	AWarsawDemolitionTarget(const FObjectInitializer& ObjectInitializer);

	virtual void SetWarsawState_Implementation(int32 State, bool bInstant) override;
	virtual int32 GetWarsawState_Implementation() const override { return static_cast<int32>(M_State); }

	// The wreck is shown; it follows the destruction by SwapDelay. Tests read it.
	UFUNCTION(BlueprintPure, Category = "Warsaw|Demolition")
	bool GetIsWreckShown() const { return bM_IsWreckShown; }

protected:
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void OnUnitDies(const ERTSDeathType DeathType) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Demolition")
	TObjectPtr<USceneComponent> TargetRoot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Demolition")
	TObjectPtr<UStaticMeshComponent> WholeMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Demolition")
	TObjectPtr<UStaticMeshComponent> WreckMesh;

	// Scorched ground under and around the wreck; fades out into the landscape.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Demolition")
	TObjectPtr<UDecalComponent> ScorchDecal;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Demolition")
	TArray<TObjectPtr<UBoxComponent>> NavBoxes;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Demolition|Meshes")
	TObjectPtr<UStaticMesh> WholeAsset;

	// Without a wreck the target disappears.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Demolition|Meshes")
	TObjectPtr<UStaticMesh> WreckAsset;

	// Without a material the wreck leaves no scorched ground.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Demolition|Scorch")
	TObjectPtr<UMaterialInterface> ScorchMaterial;

	// Middle of the scorched ground on the floor of the target.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Demolition|Scorch")
	FVector ScorchCenter = FVector::ZeroVector;

	// Half the length and half the width of the scorched ground.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Demolition|Scorch")
	FVector2D ScorchHalfSize = FVector2D(900.f, 900.f);

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Demolition")
	TArray<FWarsawNavBlock> NavBlocks;

	// The chain: every blast with its own delay.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Demolition|Effects")
	TArray<FWarsawPropEffect> Blasts;

	// Seconds after the first blast at which the wreck takes over, hidden by the biggest blast.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Demolition|Effects", meta = (ClampMin = "0", Units = "Seconds"))
	float SwapDelay = 0.f;

	// Smoke and embers that stay over the wreck.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Demolition|Effects")
	TArray<FWarsawPropEffect> WreckLoops;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Demolition|Effects")
	TObjectPtr<USoundAttenuation> BlastAttenuation;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Demolition|Effects")
	TObjectPtr<USoundConcurrency> BlastConcurrency;

	// Damage to everybody near at the moment of the swap; no radius is no damage.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Demolition|Blast damage")
	float BlastRadius = 0.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Demolition|Blast damage")
	float BlastDamage = 0.f;

	// Sacks and crates: tanks drive over them.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Demolition")
	bool bIsCrushedByTanks = false;

private:
	void ApplyMeshes();
	void ApplyScorch();
	void ShowMeshes();
	void SetupCollision();

	void StartChain();
	void PlayBlast(int32 BlastIndex);
	void OnSwap();
	void ShowWreck();
	void StartWreckLoops();
	void DealBlastDamage();
	void Restore();

	EWarsawDemolitionState M_State = EWarsawDemolitionState::Whole;
	bool bM_IsWreckShown = false;

	TArray<FTimerHandle> M_BlastTimers;
	FTimerHandle M_SwapTimer;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UNiagaraComponent>> M_Loops;
};
