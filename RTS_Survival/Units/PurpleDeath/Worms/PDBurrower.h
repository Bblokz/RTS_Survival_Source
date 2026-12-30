// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "PDBurrowPlan.h"
#include "PDWorm.h"
#include "RTS_Survival/Units/Tanks/FoldingWings/VehicleStandStill.h"
#include "PDBurrower.generated.h"

class UInstancedStaticMeshComponent;
class UNiagaraSystem;
class UPDRippleComponent;
class UStaticMesh;
class USoundBase;

/**
 * @brief The Burrower: travels under the ground, where nothing can hit it and only a ripple in the soil tells where it is.
 * It comes up beside its prey and strikes; while it is out it is soft. It goes round buildings, water and rock like any
 * vehicle, because it uses the same paths.
 * @note Setup in Blueprint: as APDWorm, MoundMesh, StoneMesh and SoilBurst.
 */
UCLASS()
class RTS_SURVIVAL_API APDBurrower : public APDWorm
{
	GENERATED_BODY()

public:
	APDBurrower(const FObjectInitializer& ObjectInitializer);

	/** @return Whether it comes or stands out of the ground; the same on every machine. */
	bool GetIsOut() const;

	/** @return Whether it can come up here: on the paths of vehicles, and nothing stands on it. */
	bool GetIsFreeAbove() const;
	/** @brief Host: an ability keeps it under or out of the ground; None lets it decide again. */
	void SetAbilityHold(const EPDBurrowHold Hold) { M_AbilityHold = Hold; }
	/** @brief Where the ripple is pushed up instead of over the unit; unset ends that. */
	void SetAbilitySoil(const TOptional<FVector>& Place) { M_AbilitySoil = Place; }
	/** @return Soil thrown by Undermine; the normal soil burst when none is set. */
	UNiagaraSystem* GetUndermineBurst() const;
	/** @return May be null. */
	USoundBase* GetUndermineSound() const;

protected:
	virtual void PostInitializeComponents() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual FPDHull GetHull() const override;
	virtual FPDWormBite GetBiteNumbers() const override;
	virtual float GetHuntRange() const override;
	virtual void SetupWeapons(int32 OwningPlayer) override;
	virtual void OnBiteStrikes(const FVector& WorldTarget) override;
	virtual void OnWormDied() override;
	virtual void OnUnitIdleAndNoNewCommands() override;

	// One mound of the ripple, with its origin on the ground.
	UPROPERTY(EditDefaultsOnly, Category = "Purple Death")
	TObjectPtr<UStaticMesh> MoundMesh;

	// Makes the mound about 220 cm wide and 55 cm high.
	UPROPERTY(EditDefaultsOnly, Category = "Purple Death")
	FVector MoundScale = FVector::OneVector;

	// Paving and clods that the ripple lifts.
	UPROPERTY(EditDefaultsOnly, Category = "Purple Death")
	TObjectPtr<UStaticMesh> StoneMesh;

	// Soil that flies where the body breaks through the ground.
	UPROPERTY(EditDefaultsOnly, Category = "Purple Death")
	TObjectPtr<UNiagaraSystem> SoilBurst;

	// Optional: the eruption of Undermine; without it SoilBurst.
	UPROPERTY(EditDefaultsOnly, Category = "Purple Death|Undermine")
	TObjectPtr<UNiagaraSystem> UndermineBurst;

	UPROPERTY(EditDefaultsOnly, Category = "Purple Death|Undermine")
	TObjectPtr<USoundBase> UndermineSound;

private:
	EPDBurrowHold M_AbilityHold = EPDBurrowHold::None;
	TOptional<FVector> M_AbilitySoil;

	UPROPERTY()
	TObjectPtr<UPDRippleComponent> M_Ripple;

	UPROPERTY()
	TObjectPtr<UInstancedStaticMeshComponent> M_Stones;

	FPDBurrowPlan M_Plan;
	FVehicleStandStill M_StandStill;
	FTimerHandle M_LookTimer;
	FTimerHandle M_BelowTimer;

	// What the hull collided with before it went under the ground for the first time.
	FCollisionResponseContainer M_HullResponses;
	bool bM_HasHullResponses = false;
	bool bM_IsBelow = false;
	bool bM_ShowsOut = false;
	float M_SoilSeconds = 0.f;
	float M_SecondsToSoil = 0.f;

	void PostInitializeComponents_CreateRipple();
	bool GetIsValidRipple() const;

	/** Ten times a second on every machine. */
	void Look();
	/** Host only: guests hear of it as a deployed part. */
	void DecideBurrow();
	FPDBurrowLook MakeLook();

	void OnOutChanged();
	void KeepBodyOut();
	void UpdateSoil();
	/** @brief Under the ground nothing touches it but its own kind, and nothing can aim at it. */
	void SetIsBelow(bool bIsBelow);
	void SetHullPassesUnder(bool bPasses);
};
