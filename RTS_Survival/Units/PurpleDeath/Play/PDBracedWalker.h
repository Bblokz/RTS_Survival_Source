// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "PDVehicle.h"
#include "RTS_Survival/Units/Tanks/FoldingWings/VehicleStandStill.h"
#include "PDBracedWalker.generated.h"

class ACPPTurretsMaster;
class UChildActorComponent;

/**
 * @brief A creature that carries its weapon on its back and has to stand and plant its legs before it may use it.
 * @note Setup in Blueprint: as APDVehicle, and TurretClass. The mesh has the socket the turret sits on.
 */
UCLASS(Abstract)
class RTS_SURVIVAL_API APDBracedWalker : public APDVehicle
{
	GENERATED_BODY()

public:
	APDBracedWalker(const FObjectInitializer& ObjectInitializer);

	ACPPTurretsMaster* GetCarriedTurret() const;
	/** @return Whether the legs are planted, or on their way there; the same on every machine. */
	bool GetIsBraced() const;

	/** An ability asks for planted legs without a weapon target; the turret holds its fire meanwhile. Host only. */
	void SetAbilityBrace(const bool bIsRequested) { bM_IsBracedForAbility = bIsRequested; }
	virtual float GetFootMarkCm() const override;

protected:
	virtual void PostInitializeComponents() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void SetupWeapons(int32 OwningPlayer) override;

	/** @return How long it has to stand braced before it may fire. */
	virtual float GetBraceSeconds() const { return 0.f; }
	/** Every machine: the turret has its owner now. */
	virtual void OnTurretReady(ACPPTurretsMaster& Turret) {}
	/** Host, several times a second while it may not fire. */
	virtual void OnWaitsForBrace(ACPPTurretsMaster& Turret) {}

	UPROPERTY(EditDefaultsOnly, Category = "Purple Death")
	TSubclassOf<ACPPTurretsMaster> TurretClass;

	UPROPERTY(EditDefaultsOnly, Category = "Purple Death")
	FName TurretSocket = TEXT("TurretSocket");

private:
	UPROPERTY()
	TObjectPtr<UChildActorComponent> M_TurretSlot;

	FVehicleStandStill M_StandStill;
	FTimerHandle M_BraceTimer;
	float M_SecondsBraced = 0.f;
	float M_SecondsWithoutTarget = 0.f;
	bool bM_IsBracedForAbility = false;

	void PostInitializeComponents_CreateTurret();
	/** Host only: guests hear of the brace as a deployed part. */
	void UpdateBrace();
	bool GetWantsBrace(const ACPPTurretsMaster& Turret);
	void OnBraceChanged();
};
