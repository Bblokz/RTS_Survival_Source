// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Environment/EnvironmentActor/EnvironmentActor.h"
#include "RTS_Survival/Environment/Warsaw/Vault/WarsawVaultTypes.h"
#include "RTS_Survival/Missions/Warsaw/State/WarsawStateful.h"
#include "WarsawSilo.generated.h"

class UAudioComponent;

/** @brief The states of WAR_Silo_1..4 in the build contract. */
UENUM(BlueprintType)
enum class EWarsawSiloState : uint8
{
	Whole = 0,
	Burning = 1,
	Burnt = 2
};

/**
 * @brief One grain silo of the seed vault. The mission calls SetWarsawState on every machine; weapons do not harm it.
 * Burning: fire climbs the shell over BurnSeconds and then keeps burning. Burnt: the roof falls in, the grain spills and glows.
 */
UCLASS()
class RTS_SURVIVAL_API AWarsawSilo : public AEnvironmentActor, public IWarsawStateful
{
	GENERATED_BODY()

public:
	AWarsawSilo(const FObjectInitializer& ObjectInitializer);

	virtual void SetWarsawState_Implementation(int32 State, bool bInstant) override;
	virtual int32 GetWarsawState_Implementation() const override { return static_cast<int32>(M_State); }

	/** @brief The mission sets this before a burn starts: a silo burns as long as its share of the vault's clock. */
	UFUNCTION(BlueprintCallable, Category = "Warsaw|Vault")
	void SetBurnSeconds(float NewBurnSeconds);

	// How far the fire has climbed: 0 at the foot, 1 at the roof.
	UFUNCTION(BlueprintPure, Category = "Warsaw|Vault")
	float GetBurnProgress() const { return M_BurnProgress; }

	// Loops that run now; tests read it.
	UFUNCTION(BlueprintPure, Category = "Warsaw|Vault")
	int32 GetNumLoops() const { return M_Loops.Num(); }

	UFUNCTION(BlueprintPure, Category = "Warsaw|Vault")
	bool GetIsRoofFalling() const { return bM_IsRoofFalling; }

	virtual void Tick(float DeltaTime) override;

protected:
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Vault")
	TObjectPtr<USceneComponent> SiloRoot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Vault")
	TObjectPtr<UStaticMeshComponent> WholeMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Vault")
	TObjectPtr<UStaticMeshComponent> RoofMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Vault")
	TObjectPtr<UStaticMeshComponent> NumberMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Vault")
	TObjectPtr<UStaticMeshComponent> SpoutMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Vault")
	TObjectPtr<UStaticMeshComponent> BurntMesh;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Vault|Meshes")
	TObjectPtr<UStaticMesh> WholeAsset;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Vault|Meshes")
	TObjectPtr<UStaticMesh> RoofAsset;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Vault|Meshes")
	TObjectPtr<UStaticMesh> SpoutAsset;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Vault|Meshes")
	TObjectPtr<UStaticMesh> BurntAsset;

	// Plates 1 to 4.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Vault|Meshes")
	TArray<TObjectPtr<UStaticMesh>> NumberAssets;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Vault", meta = (ClampMin = "1", ClampMax = "4"))
	int32 SiloNumber = 1;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Vault", meta = (ClampMin = "1", Units = "Seconds"))
	float BurnSeconds = 30.f;

	// Loops while it burns; Delay is a share of BurnSeconds (0 to 1), so the fire climbs.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Vault|Effects")
	TArray<FWarsawPropEffect> FireLoops;

	// Loops that stay in the burnt silo.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Vault|Effects")
	TArray<FWarsawPropEffect> SmoulderLoops;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Vault|Effects")
	FWarsawPropEffect IgniteEffect;

	// Played in the moment the roof falls.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Vault|Effects")
	TArray<FWarsawPropEffect> CollapseEffects;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Vault|Effects")
	TObjectPtr<USoundBase> FireSound;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Vault|Effects")
	TObjectPtr<USoundAttenuation> FireAttenuation;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Vault|Effects")
	TObjectPtr<USoundConcurrency> FireConcurrency;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Vault|Effects")
	TObjectPtr<USoundAttenuation> CollapseAttenuation;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Vault|Effects")
	TObjectPtr<USoundConcurrency> CollapseConcurrency;

private:
	void ApplyMeshes();
	void ShowState();
	void ClearRunning();

	void StartWhole();
	void StartBurning(bool bInstant);
	void StartBurnt(bool bInstant);
	void ShowBurntSilo(float Heat);

	void OnBurnStep();
	void OnCoolStep();
	void StartFireLoop(int32 LoopIndex);
	void StartSmoulder();
	void StartFireSound();

	// Height of the burnt part and glow of the grain; the vault material reads them.
	void SetBurnLook(float Progress, float Heat);

	EWarsawSiloState M_State = EWarsawSiloState::Whole;
	float M_BurnProgress = 0.f;
	float M_Heat = 0.f;
	float M_RoofFallSeconds = 0.f;
	bool bM_IsRoofFalling = false;
	// A state set before BeginPlay starts its loops there.
	bool bM_AreLoopsPending = false;
	int32 M_NextFireLoop = 0;

	FTimerHandle M_StepTimer;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UNiagaraComponent>> M_Loops;

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> M_FireSound;
};
