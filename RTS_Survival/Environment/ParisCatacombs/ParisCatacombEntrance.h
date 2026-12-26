// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Environment/EnvironmentActor/EnvironmentActor.h"

#include "ParisCatacombEntrance.generated.h"

class UBoxComponent;
class UNiagaraSystem;
class USoundAttenuation;
class USoundBase;
class USoundConcurrency;
class UStaticMeshComponent;

// Played once, only when the seal gives way during play.
USTRUCT(BlueprintType)
struct FParisCatacombBurstEffects
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Catacombs")
	TObjectPtr<UNiagaraSystem> Effect;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Catacombs", meta=(ClampMin="0.01"))
	float EffectScale = 1.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Catacombs")
	TObjectPtr<USoundBase> Sound;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Catacombs")
	TObjectPtr<USoundAttenuation> SoundAttenuation;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Catacombs")
	TObjectPtr<USoundConcurrency> SoundConcurrency;
};

/**
 * @brief A catacomb entrance under a Harvest seal on Coop_Paris. The mission calls SetBurst on both players' machines;
 * the actor sends nothing itself. Meshes, blockers and effects are set in the Blueprint.
 */
UCLASS()
class AParisCatacombEntrance : public AEnvironmentActor
{
	GENERATED_BODY()

public:
	AParisCatacombEntrance(const FObjectInitializer& ObjectInitializer);

	// Swaps between the sealed and the burst entrance. Repeated calls do nothing; a call before BeginPlay shows the
	// final state without effects.
	UFUNCTION(BlueprintCallable, Category="Catacombs")
	void SetBurst(const bool bBurst);

	UFUNCTION(BlueprintPure, Category="Catacombs")
	bool GetIsBurst() const { return bM_IsBurst; }

	// Middle of the opening at street level: the nest organism (8 m across) stands here.
	UFUNCTION(BlueprintPure, Category="Catacombs")
	FTransform GetNestTransform() const;

protected:
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Catacombs")
	TObjectPtr<USceneComponent> EntranceRoot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Catacombs")
	TObjectPtr<UStaticMeshComponent> SealedMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Catacombs")
	TObjectPtr<UStaticMeshComponent> BurstMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Catacombs")
	TObjectPtr<USceneComponent> NestAnchor;

	// The shaft is never walkable: the same three boxes block both states, so a burst costs no navigation rebuild.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Catacombs")
	TObjectPtr<UBoxComponent> NavBlockA;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Catacombs")
	TObjectPtr<UBoxComponent> NavBlockB;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Catacombs")
	TObjectPtr<UBoxComponent> NavBlockC;

	// State shown when the map starts, and in the editor.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Catacombs")
	bool bStartsBurst = false;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Catacombs")
	FParisCatacombBurstEffects BurstEffects;

private:
	void BeginPlay_SetupCollision() const;

	UBoxComponent* CreateNavBlock(const FName& BlockName, const float Yaw);
	void ApplyState() const;
	void PlayBurstEffects() const;

	bool bM_IsBurst = false;
	// A SetBurst before BeginPlay wins over bStartsBurst.
	bool bM_IsStateRequested = false;
};
