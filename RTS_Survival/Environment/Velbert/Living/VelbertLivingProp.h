// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Environment/DestructableEnvActor/DestructableEnvActor.h"
#include "VelbertLivingTypes.h"
#include "VelbertLivingProp.generated.h"

class UAudioComponent;
class UBoxComponent;
class UNiagaraSystem;
class USoundAttenuation;
class USoundBase;
class USoundConcurrency;
class UStaticMeshComponent;

/** How a prop gives way to tracks and shells; only read when bCanBeHit is on. */
USTRUCT(BlueprintType)
struct FVelbertLivingFall
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert Living")
	ECrushDestructionType CrushedBy = ECrushDestructionType::AnyTank;

	// Long things take a very small value: they must sink, not swing a post through the air.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert Living", meta = (ClampMin = "0.001"))
	float TipSpeedScale = 0.1f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert Living")
	float SinkDepth = 300.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert Living")
	float SinkSeconds = 2.6f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert Living")
	TObjectPtr<USoundBase> Sound;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert Living")
	TObjectPtr<USoundAttenuation> Attenuation;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert Living")
	TObjectPtr<USoundConcurrency> Concurrency;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert Living")
	TObjectPtr<UNiagaraSystem> Dust;
};

/**
 * @brief Parent of every small moving thing on Ger_Velbert; the Blueprints below it only hold values. The motion is in the
 * vertex shader and nothing ticks: UVelbertLivingSubsystem tells it the state of its host and when the ear is near.
 */
UCLASS()
class RTS_SURVIVAL_API AVelbertLivingProp : public ADestructableEnvActor
{
	GENERATED_BODY()

public:
	// The state that followers get when the actor they follow was destroyed.
	static constexpr int32 HostIsGone = -1;

	AVelbertLivingProp(const FObjectInitializer& ObjectInitializer);

	FName GetFollowTag() const { return FollowTag; }

	/** @brief Called by the subsystem when the followed actor changed. @param bInstant No fades, no sound. */
	UFUNCTION(BlueprintCallable, Category = "Velbert Living")
	void ApplyHostState(int32 State, bool bInstant);

	/** @brief Starts the loop in step with the mesh when the ear comes near, stops it when the ear leaves. */
	void UpdateSound(bool bHasPlayer, const FVector& Ear);

	UFUNCTION(BlueprintPure, Category = "Velbert Living")
	bool GetIsSounding() const;

	/** @return The second of the 24 s loop that the mesh shows now. */
	UFUNCTION(BlueprintPure, Category = "Velbert Living")
	float GetLoopSecond() const;

	UFUNCTION(BlueprintPure, Category = "Velbert Living")
	FVelbertLivingLook GetLook() const { return M_Look; }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void OnUnitDies(const ERTSDeathType DeathType) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Velbert Living")
	TObjectPtr<UStaticMeshComponent> MainMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Velbert Living")
	TObjectPtr<UAudioComponent> Sound;

	// Infantry walk round this box; the vehicles that may crush the prop path through it.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Velbert Living")
	TObjectPtr<UBoxComponent> NavBlock;

	// Tag of the mission actor whose state this prop follows (VEL_Mill_1, VEL_Lie_2, VEL_Dummy_1_4). None = always the
	// default look. Never give the prop itself such a tag: the mission expects one actor per tag.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert Living")
	FName FollowTag;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert Living")
	FVelbertLivingLook DefaultLook;

	// State of the followed actor -> look; -1 = it was destroyed. A state that is not listed gives the default look.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert Living")
	TMap<int32, FVelbertLivingLook> LookPerHostState;

	// The house or pole that this hangs on: when it dies the prop falls with it.
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "Velbert Living")
	TObjectPtr<AActor> HangsOn;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert Living")
	bool bCanBeHit = true;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert Living")
	FVelbertLivingFall Fall;

	// Offset of motion and sound in the loop. Below 0: random at BeginPlay, so that no two are in step.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert Living")
	float PhaseSeconds = -1.f;

	// A fire on a wreck (a look with effects and soot) has burnt down after this time. Shown at once, it is out already.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert Living", meta = (ClampMin = "0.1"))
	float BurnDownSeconds = 40.f;

	// Distance from the ear at which the loop starts; the silent radius of the attenuation.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert Living")
	float HearDistance = 3600.f;

private:
	void BeginPlay_SetupFalling();
	void BeginPlay_SetupHost();
	void ApplyLook(const FVelbertLivingLook& Look, bool bInstant);
	void ShowEffects(bool bShow, bool bInstant) const;
	void SetLightShare(float Share) const;
	void StartBurningDown(bool bInstant);
	void StopBurningDown();
	void OnBurnStep();
	void ShowBurntOut(bool bInstant);
	void SinkAway(ERTSDeathType DeathType);
	bool GetIsValidMainMesh() const;

	UFUNCTION()
	void OnHangsOnDestroyed(AActor* DestroyedActor);
	void OnHangsOnDied();

	FVelbertLivingLook M_Look;
	FVelbertLivingMotion M_Motion;
	FDelegateHandle M_HangsOnDiedHandle;
	FTimerHandle M_BurnTimer;
	int32 M_BurnStepsLeft = 0;
	bool bM_IsFalling = false;
};
