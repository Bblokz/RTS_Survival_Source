// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"

#include "MiningWheelsComponent.generated.h"

class ATankMaster;
class UAnimSequence;
class UHarvester;
class UNiagaraComponent;
class UNiagaraSystem;
class USkeletalMeshComponent;
class UStaticMesh;
class UStaticMeshComponent;
class UWallTankBreachComponent;

/**
 * @brief Bucket wheels in front of a tank (the KV-5 "Quarryman"): drives its UHarvester's gathering, shows the load in
 * the hopper, and grinds walls, expansions and soldiers the wheels touch. Damage and breaches are server-only.
 * @note Needs a UHarvester, a skeletal mesh component M_GearComponentName and a static one M_CargoComponentName.
 */
UCLASS(ClassGroup=(RTS), meta=(BlueprintSpawnableComponent))
class RTS_SURVIVAL_API UMiningWheelsComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UMiningWheelsComponent();

	/** @return The wheels of this unit, or null. Wall breaches and navigation filters ask for them. */
	static const UMiningWheelsComponent* GetWheelsOf(const AActor* Actor);

	/** @brief The wheels cut before the hull arrives: grows a breach box (tank space) forward over them. */
	void ExtendBreachBox(FBox& InOutLocalHullBox) const;

	/** @return Share of travel speed kept while cutting a wall; replaces the wall's own share for this class. */
	float GetWallPushSpeedShare() const { return M_WallPushSpeedShare; }

	/** @return Damage dealt so far by the wheels; tests read it. */
	float GetTotalGrindDamage() const { return M_TotalGrindDamage; }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	// ---- Mining. Cargo is multiplied by the harvester's own yield factor, as for every harvester. ----
	UPROPERTY(EditDefaultsOnly, Category = "Wheels|Mining", meta = (ClampMin = "1"))
	int32 M_RadixiteCargo = 400;

	UPROPERTY(EditDefaultsOnly, Category = "Wheels|Mining", meta = (ClampMin = "1", Units = "Centimeters"))
	float M_ResourceAcceptanceRadius = 250.f;

	// Hull centre to the point where the wheels cut.
	UPROPERTY(EditDefaultsOnly, Category = "Wheels|Mining", meta = (ClampMin = "1", Units = "Centimeters"))
	float M_StrikeDistance = 600.f;

	// Slot of the harvest order on the command card (the KV-5's fifth slot is empty).
	UPROPERTY(EditDefaultsOnly, Category = "Wheels|Mining", meta = (ClampMin = "0"))
	int32 M_HarvestAbilityIndex = 4;

	// ---- Look ----
	UPROPERTY(EditDefaultsOnly, Category = "Wheels|Look")
	FName M_GearComponentName = TEXT("MiningGear");

	UPROPERTY(EditDefaultsOnly, Category = "Wheels|Look")
	FName M_CargoComponentName = TEXT("Cargo");

	UPROPERTY(EditDefaultsOnly, Category = "Wheels|Look")
	TObjectPtr<UAnimSequence> M_IdleAnimation;

	UPROPERTY(EditDefaultsOnly, Category = "Wheels|Look")
	TObjectPtr<UAnimSequence> M_MineAnimation;

	UPROPERTY(EditDefaultsOnly, Category = "Wheels|Look")
	TObjectPtr<UAnimSequence> M_GrindAnimation;

	// Fill stages from least to most; stage i shows from i / count of the capacity on.
	UPROPERTY(EditDefaultsOnly, Category = "Wheels|Look")
	TArray<TObjectPtr<UStaticMesh>> M_CargoStages;

	// Chips at the wheels while they mine or grind.
	UPROPERTY(EditDefaultsOnly, Category = "Wheels|Look")
	TObjectPtr<UNiagaraSystem> M_CuttingEffect;

	// ---- Grinding. TUNABLE, untested balance numbers. ----
	// Centre and half size of the wheels in tank space.
	UPROPERTY(EditDefaultsOnly, Category = "Wheels|Grinding")
	FVector M_WheelBoxCenter = FVector(533.f, 0.f, 135.f);

	UPROPERTY(EditDefaultsOnly, Category = "Wheels|Grinding")
	FVector M_WheelBoxExtent = FVector(115.f, 175.f, 125.f);

	UPROPERTY(EditDefaultsOnly, Category = "Wheels|Grinding", meta = (ClampMin = "0"))
	float M_SoldierDamagePerSecond = 120.f;

	UPROPERTY(EditDefaultsOnly, Category = "Wheels|Grinding", meta = (ClampMin = "0"))
	float M_StructureDamagePerSecond = 250.f;

	UPROPERTY(EditDefaultsOnly, Category = "Wheels|Grinding", meta = (ClampMin = "0.05", ClampMax = "1.0"))
	float M_WallPushSpeedShare = 0.9f;

	UPROPERTY(EditDefaultsOnly, Category = "Wheels|Grinding", meta = (ClampMin = "0.05", Units = "Seconds"))
	float M_CheckIntervalSeconds = 0.2f;

	// The wheels keep turning this long after the last thing they cut.
	UPROPERTY(EditDefaultsOnly, Category = "Wheels|Grinding", meta = (ClampMin = "0", Units = "Seconds"))
	float M_GrindLingerSeconds = 1.f;

	UPROPERTY()
	TWeakObjectPtr<ATankMaster> M_Tank;

	UPROPERTY()
	TWeakObjectPtr<UHarvester> M_Harvester;

	UPROPERTY()
	TWeakObjectPtr<USkeletalMeshComponent> M_Gear;

	UPROPERTY()
	TWeakObjectPtr<UStaticMeshComponent> M_Cargo;

	UPROPERTY()
	TWeakObjectPtr<UNiagaraComponent> M_CuttingEffectComponent;

	// Walls the wheels are cutting now; each is told when the wheels leave it.
	TSet<TWeakObjectPtr<UWallTankBreachComponent>> M_WallsInContact;

	FTimerHandle M_CheckTimer;
	FTimerHandle M_MineFinishedTimer;
	FDelegateHandle M_HarvestAnimationHandle;
	double M_GrindUntilSeconds = 0.0;
	int32 M_ShownCargoStage = INDEX_NONE;
	float M_TotalGrindDamage = 0.f;
	bool bM_IsMining = false;
	bool bM_IsGrinding = false;

	bool GetIsValidTank() const;
	bool GetIsValidHarvester() const;
	bool GetIsValidGear() const;

	void BeginPlay_InitReferences();
	void BeginPlay_SetUpMiningNextTick();
	void SetUpMining();
	void OnHarvestAnimation(bool bIsPlaying);
	void OnMineAnimationFinished();

	void CheckWheels();
	/** @return True when the wheels cut something this check. */
	bool GrindWhatTheWheelsTouch();
	bool GrindActor(AActor& Actor);
	bool TryCutWall(AActor& Actor, TSet<TWeakObjectPtr<UWallTankBreachComponent>>& InOutWallsNow);
	bool DamageActor(AActor& Actor, float DamagePerSecond);
	void ReleaseWallsLeftBehind(const TSet<TWeakObjectPtr<UWallTankBreachComponent>>& WallsNow);

	void UpdateGrindLook(bool bCutSomething);
	void UpdateCargoLook();
	void PlayGear(UAnimSequence* Animation, bool bLoop, float PlayRate) const;
	void SetCuttingEffectActive(bool bActive);
};
