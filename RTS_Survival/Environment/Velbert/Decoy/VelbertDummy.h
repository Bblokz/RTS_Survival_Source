// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Environment/DestructableEnvActor/DestructableEnvActor.h"
#include "RTS_Survival/Environment/Velbert/Decoy/VelbertDecoyTypes.h"
#include "RTS_Survival/Environment/Warsaw/Vault/WarsawVaultTypes.h"
#include "RTS_Survival/Missions/Velbert/State/VelbertStateful.h"
#include "VelbertDummy.generated.h"

class UAudioComponent;

// The numbers are the states of VEL_Dummy_<lie>_<1..4> in the build contract: do not reorder.
UENUM(BlueprintType)
enum class EVelbertDummyState : uint8
{
	EmptyPlot = 0,
	Standing = 1,
	Lit = 2,
	Burnt = 3
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnVelbertDummyStateChanged, EVelbertDummyState, State, bool, bInstant);

/**
 * @brief A hall or the gasometer of a decoy works: canvas, felt and boards on telegraph poles. The player raises it, its lamps go
 * on with the lie, shells tear holes into it, and without health it burns down to its posts.
 * @note The Blueprint sets meshes, health, lamps and fires, and adds one WallHoleDamage component for the mesh "StaticMesh".
 */
UCLASS()
class RTS_SURVIVAL_API AVelbertDummy : public ADestructableEnvActor, public IVelbertStateful
{
	GENERATED_BODY()

public:
	AVelbertDummy(const FObjectInitializer& ObjectInitializer);

	virtual void SetVelbertState_Implementation(int32 State, bool bInstant) override;
	virtual int32 GetVelbertState_Implementation() const override { return static_cast<int32>(M_State); }

	// The fire has finished and only the burnt frame is left. Tests read it.
	UFUNCTION(BlueprintPure, Category = "Velbert|Dummy")
	bool GetIsBurntDown() const { return M_State == EVelbertDummyState::Burnt && M_Change == EChange::None; }

	UPROPERTY(BlueprintAssignable, Category = "Velbert|Dummy")
	FOnVelbertDummyStateChanged OnVelbertStateChanged;

protected:
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void OnUnitDies(const ERTSDeathType DeathType) override;
	virtual float TakeDamage(float DamageAmount, FDamageEvent const& DamageEvent, AController* EventInstigator,
	                         AActor* DamageCauser) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Dummy")
	TObjectPtr<USceneComponent> DummyRoot;

	// The standing dummy. The name is the default wall mesh of the hole component.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Dummy")
	TObjectPtr<UStaticMeshComponent> StaticMesh;

	// Pegs, stacked poles, rolled canvas.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Dummy")
	TObjectPtr<UStaticMeshComponent> PlotMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Dummy")
	TObjectPtr<UStaticMeshComponent> BurntMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Dummy")
	TArray<TObjectPtr<UPointLightComponent>> Lights;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Dummy")
	TArray<TObjectPtr<UBoxComponent>> NavBoxes;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Dummy|Meshes")
	TObjectPtr<UStaticMesh> StandingAsset;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Dummy|Meshes")
	TObjectPtr<UStaticMesh> PlotAsset;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Dummy|Meshes")
	TObjectPtr<UStaticMesh> BurntAsset;

	// The same in all states, so no path changes when a dummy is raised or burns.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Dummy")
	TArray<FWarsawNavBlock> NavBlocks;

	// 0 fresh from the depot, 1 grey from four winters.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Dummy", meta = (ClampMin = "0", ClampMax = "1"))
	float Wear = 0.5f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Dummy")
	TArray<FVelbertDecoyLamp> Lamps;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Dummy|Effects", meta = (ClampMin = "0.1", Units = "Seconds"))
	float RaiseSeconds = 7.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Dummy|Effects", meta = (ClampMin = "0.1", Units = "Seconds"))
	float BurnSeconds = 14.f;

	// Hammering, dust while it goes up. Delays in seconds.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Dummy|Effects")
	TArray<FWarsawPropEffect> RaiseEffects;

	// Flames that stay while it burns; the delay is the share of the burn (0 to 1) at which each starts.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Dummy|Effects")
	TArray<FWarsawPropEffect> FireLoops;

	// One-shots of the fire and the fall; the delay is the share of the burn.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Dummy|Effects")
	TArray<FWarsawPropEffect> FireBursts;

	// What still burns in the heap afterwards.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Dummy|Effects")
	TArray<FWarsawPropEffect> SmoulderLoops;

	// The light of the fire on the ground; its lamp starts with the burn and dies with the flames.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Dummy|Effects")
	FVelbertDecoyLamp FireLamp;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Dummy")
	TObjectPtr<UPointLightComponent> FireLight;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Dummy|Effects")
	TObjectPtr<USoundBase> FireSound;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Dummy|Effects")
	TObjectPtr<USoundAttenuation> SoundAttenuation;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Dummy|Effects")
	TObjectPtr<USoundConcurrency> SoundConcurrency;

private:
	// What moves right now; None is a look at rest and costs nothing.
	enum class EChange : uint8 { None, Raising, Switching, Burning, Cooling };

	void WriteFixedLook();
	void ShowRest();
	void SetupCollision();
	void StopChange();
	void StartChange(EChange NewChange, float Seconds);
	void OnChangeStep();
	void OnChangeDone();

	void StepRaise(float Alpha);
	void StepSwitch(float Alpha);
	void StepBurn(float Alpha);
	void StepCool(float Alpha);
	void PlayDue(const TArray<FWarsawPropEffect>& Effects, int32& InOutNext, float Now);

	void StartFire();
	void StartSmoulder();
	void Rebuild(EVelbertDummyState NewState);
	void WriteStandingLook(const FVelbertDecoyLook& Look);

	EVelbertDummyState M_State = EVelbertDummyState::EmptyPlot;
	EChange M_Change = EChange::None;
	float M_ChangeSeconds = 1.f;
	float M_ChangeTime = 0.f;
	// Light the lamps are at, and where the switch takes them.
	float M_Glow = 0.f;
	// How far it was up when the last change began or ended.
	float M_Raise = 1.f;
	float M_GlowFrom = 0.f;
	float M_FullHealth = 0.f;
	float M_Phase = 0.f;

	int32 M_NextLoop = 0;
	int32 M_NextBurst = 0;
	int32 M_NextRaiseEffect = 0;
	FTimerHandle M_StepTimer;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UNiagaraComponent>> M_Loops;

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> M_FireSound;
};
