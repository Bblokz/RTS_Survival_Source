// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Environment/DestructableEnvActor/DestructableEnvActor.h"
#include "RTS_Survival/Environment/Warsaw/Vault/WarsawVaultTypes.h"
#include "RTS_Survival/Missions/Velbert/State/VelbertStateful.h"

#include "VelbertMill.generated.h"

// The numbers are the states of VEL_Mill_1..3 in the build contract: do not reorder.
UENUM(BlueprintType)
enum class EVelbertMillState : uint8
{
	Lit = 0,
	Dark = 1,
	Destroyed = 2
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnVelbertMillStateChanged, EVelbertMillState, State, bool, bInstant);

/**
 * @brief One of the three hammer mills that hide the tank workshop on Ger_Velbert. The mission turns its light on and off;
 * shells break holes into it and at zero health it falls into its ruin, which keeps the actor, the tag and the way round it.
 * @note The Blueprint adds what changes with the light as components with the tags Lit, Dark and Destroyed (several are
 * allowed), and one WallHoleDamage component for the mesh "StaticMesh". Effects and lights with the tag Burning are the
 * big fires of a fall in play: they go out by themselves after BurnSeconds and never show after a checkpoint. No graph is
 * needed.
 */
UCLASS()
class RTS_SURVIVAL_API AVelbertMill : public ADestructableEnvActor, public IVelbertStateful
{
	GENERATED_BODY()

public:
	AVelbertMill(const FObjectInitializer& ObjectInitializer);

	virtual void SetVelbertState_Implementation(int32 State, bool bInstant) override;
	virtual int32 GetVelbertState_Implementation() const override { return static_cast<int32>(M_State); }

	// The ruin is shown; it follows the destruction by SwapDelay. Tests read it.
	UFUNCTION(BlueprintPure, Category = "Velbert|Mill")
	bool GetIsRuinShown() const { return bM_IsRuinShown; }

	// The big fires of a fall still burn. Tests read it.
	UFUNCTION(BlueprintPure, Category = "Velbert|Mill")
	bool GetIsBurning() const { return bM_IsBurning; }

	UPROPERTY(BlueprintAssignable, Category = "Velbert|Mill")
	FOnVelbertMillStateChanged OnVelbertStateChanged;

protected:
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void OnUnitDies(const ERTSDeathType DeathType) override;
	virtual float TakeDamage(float DamageAmount, FDamageEvent const& DamageEvent, AController* EventInstigator,
	                         AActor* DamageCauser) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Mill")
	TObjectPtr<USceneComponent> MillRoot;

	// The standing house. The name is the default wall mesh of the hole component.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Mill")
	TObjectPtr<UStaticMeshComponent> StaticMesh;

	// Glowing windows, open doors, lamps.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Mill")
	TObjectPtr<UStaticMeshComponent> LitMesh;

	// Covers in front of the windows, doors shut.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Mill")
	TObjectPtr<UStaticMeshComponent> DarkMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Mill")
	TObjectPtr<UStaticMeshComponent> RuinMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Mill")
	TArray<TObjectPtr<UBoxComponent>> NavBoxes;

	// The same for house and ruin, so no path changes when a mill falls.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Mill")
	TArray<FWarsawNavBlock> NavBlocks;

	// Heard once when the player throws the switch.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Mill|Effects")
	FWarsawPropEffect CoversDown;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Mill|Effects")
	FWarsawPropEffect CoversUp;

	// The fall: every blast with its own delay.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Mill|Effects")
	TArray<FWarsawPropEffect> Blasts;

	// Seconds after the last hit at which the ruin takes over, hidden by the biggest cloud.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Mill|Effects", meta = (ClampMin = "0", Units = "Seconds"))
	float SwapDelay = 0.f;

	// How long the parts with the tag Burning burn after a fall in play; their lights fade over the last seconds.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Mill|Effects", meta = (ClampMin = "0", Units = "Seconds"))
	float BurnSeconds = 0.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Mill|Effects")
	TObjectPtr<USoundAttenuation> SoundAttenuation;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Mill|Effects")
	TObjectPtr<USoundConcurrency> SoundConcurrency;

private:
	void ShowState(bool bInstant);
	void SetupCollision();

	void SwitchLight(EVelbertMillState NewState, bool bInstant);
	void StartFall();
	void PlayBlast(int32 BlastIndex);
	void ShowRuin(bool bInstant);
	void Restore(EVelbertMillState NewState);

	void StartBurning();
	void DimBurningLights();
	void StopBurning(bool bInstant);

	EVelbertMillState M_State = EVelbertMillState::Lit;
	bool bM_IsRuinShown = false;
	bool bM_IsBurning = false;

	// One is the brightness set in the Blueprint.
	float M_BurnLightShare = 1.f;

	float M_FullHealth = 0.f;

	TArray<FTimerHandle> M_BlastTimers;
	FTimerHandle M_SwapTimer;
	FTimerHandle M_BurnTimer;
};
