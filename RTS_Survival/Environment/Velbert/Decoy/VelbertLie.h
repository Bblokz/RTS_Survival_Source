// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Environment/EnvironmentActor/EnvironmentActor.h"
#include "RTS_Survival/Environment/Velbert/Decoy/VelbertDecoyTypes.h"
#include "RTS_Survival/Environment/Warsaw/Vault/WarsawVaultTypes.h"
#include "RTS_Survival/Missions/Velbert/State/VelbertStateful.h"
#include "VelbertLie.generated.h"

// The numbers are the states of VEL_Lie_1..3 in the build contract: do not reorder.
UENUM(BlueprintType)
enum class EVelbertLieState : uint8
{
	Dark = 0,
	Lit = 1,
	Fallen = 2
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnVelbertLieStateChanged, EVelbertLieState, State, bool, bInstant);

/** @brief One piece of a lie. A piece with a fallen mesh changes to it when the lie falls; without one it stays and turns black. */
USTRUCT(BlueprintType)
struct FVelbertLiePart
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Part")
	TObjectPtr<UStaticMesh> Mesh = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Part")
	TObjectPtr<UStaticMesh> FallenMesh = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Part")
	FVector Place = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Part")
	float Yaw = 0.f;

	// Chimneys tip over towards this direction (degrees, 0 = north); below zero the piece sinks where it stands.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Part")
	float TipYaw = -1.f;

	// Seconds after the lie begins to fall.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Part", meta = (ClampMin = "0", Units = "Seconds"))
	float FallDelay = 0.f;

	// Painted ground and rails throw no shadow worth drawing.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Part")
	bool bCastsShadow = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Part")
	bool bStopsShells = false;
};

/**
 * @brief Everything of a decoy works that is not a hall: ring track, still wagons, chimneys, light strings, switch post, fire
 * troughs, painted ground. The switch lights it; when the bombers have seen through it, it falls.
 */
UCLASS()
class RTS_SURVIVAL_API AVelbertLie : public AEnvironmentActor, public IVelbertStateful
{
	GENERATED_BODY()

public:
	AVelbertLie(const FObjectInitializer& ObjectInitializer);

	virtual void SetVelbertState_Implementation(int32 State, bool bInstant) override;
	virtual int32 GetVelbertState_Implementation() const override { return static_cast<int32>(M_State); }

	// Nothing moves any more. Tests read it.
	UFUNCTION(BlueprintPure, Category = "Velbert|Lie")
	bool GetIsAtRest() const { return not bM_IsChanging; }

	UPROPERTY(BlueprintAssignable, Category = "Velbert|Lie")
	FOnVelbertLieStateChanged OnVelbertStateChanged;

protected:
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Lie")
	TObjectPtr<USceneComponent> LieRoot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Lie")
	TArray<TObjectPtr<UStaticMeshComponent>> Meshes;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Lie")
	TArray<TObjectPtr<UStaticMeshComponent>> FallenMeshes;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Lie")
	TArray<TObjectPtr<UPointLightComponent>> Lights;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Lie")
	TArray<TObjectPtr<UBoxComponent>> NavBoxes;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Lie")
	TArray<FVelbertLiePart> Parts;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Lie")
	TArray<FVelbertDecoyLamp> Lamps;

	// The same in all states.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Lie")
	TArray<FWarsawNavBlock> NavBlocks;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Lie", meta = (ClampMin = "0", ClampMax = "1"))
	float Wear = 0.5f;

	// The knife switches: heard when the light goes on or off.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Lie|Effects")
	FWarsawPropEffect SwitchEffect;

	// The fall, each with its own delay in seconds.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Lie|Effects")
	TArray<FWarsawPropEffect> FallEffects;

	// What burns and smokes on after the fall.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Lie|Effects")
	TArray<FWarsawPropEffect> SmoulderLoops;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Lie|Effects")
	TObjectPtr<USoundAttenuation> SoundAttenuation;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Lie|Effects")
	TObjectPtr<USoundConcurrency> SoundConcurrency;

private:
	void WriteFixedLook();
	void ShowRest();
	void ShowPart(int32 PartIndex, float FallAlpha);
	void StopChange();
	void StartChange();
	void OnChangeStep();
	bool StepLight();
	bool StepFall();
	void WriteGlow(float Glow);
	void SetupCollision();
	void StartSmoulder();

	EVelbertLieState M_State = EVelbertLieState::Dark;
	bool bM_IsChanging = false;
	float M_ChangeTime = 0.f;
	float M_Glow = 0.f;
	float M_GlowFrom = 0.f;
	int32 M_NextFallEffect = 0;
	FTimerHandle M_StepTimer;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UNiagaraComponent>> M_Loops;
};
