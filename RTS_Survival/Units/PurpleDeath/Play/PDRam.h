// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "PDVehicle.h"
#include "PDRam.generated.h"

class UPDRamDrillComponent;
class UStaticMeshComponent;

/**
 * @brief The Ram: thick in front, soft behind and without a gun. It drives up to a vehicle or building it is ordered to
 * attack and drills into it for as long as its bow is against it.
 * @note Setup in Blueprint: as APDVehicle, and a USpikedHullComponent whose ram breaks heavy walls and houses.
 */
UCLASS()
class RTS_SURVIVAL_API APDRam : public APDVehicle
{
	GENERATED_BODY()

public:
	APDRam(const FObjectInitializer& ObjectInitializer);

	UPDRamDrillComponent* GetDrill() const { return Drill; }

	/** How far it looks for prey; its drill alone would only see what it touches. */
	virtual float GetVehicleHighestWeaponRange() const override;

protected:
	virtual FPDHull GetHull() const override;
	virtual void SetupWeapons(int32 OwningPlayer) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Purple Death")
	TObjectPtr<UPDRamDrillComponent> Drill;

private:
	// Shows nothing: the weapon code measures from a mesh.
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> M_DrillPoint;

	void OnDrillStab(const FVector& WorldTarget);
};
