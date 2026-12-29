// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "PDVehicle.h"
#include "RTS_Survival/Units/Tanks/FoldingWings/VehicleStandStill.h"
#include "PDQuillWalker.generated.h"

class APDQuillTurret;
class UChildActorComponent;

/**
 * @brief The Quill Walker: throws a spike of glass at armour from far away. It has to stand and plant its legs first,
 * and it cannot hit what is near.
 * @note Setup in Blueprint: as APDVehicle, and QuillTurretClass. The mesh has the socket the turret sits on.
 */
UCLASS()
class RTS_SURVIVAL_API APDQuillWalker : public APDVehicle
{
	GENERATED_BODY()

public:
	APDQuillWalker(const FObjectInitializer& ObjectInitializer);

	APDQuillTurret* GetQuillTurret() const;
	/** @return Whether the legs are planted, or on their way there; the same on every machine. */
	bool GetIsBraced() const;

protected:
	virtual void PostInitializeComponents() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual FPDHull GetHull() const override;
	virtual void SetupWeapons(int32 OwningPlayer) override;

	UPROPERTY(EditDefaultsOnly, Category = "Purple Death")
	TSubclassOf<APDQuillTurret> QuillTurretClass;

	UPROPERTY(EditDefaultsOnly, Category = "Purple Death")
	FName TurretSocket = TEXT("TurretSocket");

private:
	UPROPERTY()
	TObjectPtr<UChildActorComponent> M_TurretSlot;

	FVehicleStandStill M_StandStill;
	FTimerHandle M_BraceTimer;
	float M_SecondsBraced = 0.f;

	void PostInitializeComponents_CreateTurret();
	/** Host only: guests hear of the brace as a deployed part. */
	void UpdateBrace();
	void OnBraceChanged();
	void OnQuillShot();
};
