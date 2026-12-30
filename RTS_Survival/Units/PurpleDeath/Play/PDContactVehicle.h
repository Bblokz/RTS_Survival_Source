// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "PDContactWeaponComponent.h"
#include "PDVehicle.h"
#include "PDContactVehicle.generated.h"

class UStaticMeshComponent;

/**
 * @brief A creature without a gun that has to come to its target: it drives up to what it is ordered to attack, turns its
 * bow to it on the spot and stabs for as long as the bow is against it.
 * @note Setup in Blueprint: as APDVehicle, and the effects of ContactWeapon.
 */
UCLASS(Abstract)
class RTS_SURVIVAL_API APDContactVehicle : public APDVehicle
{
	GENERATED_BODY()

public:
	APDContactVehicle(const FObjectInitializer& ObjectInitializer);

	UPDContactWeaponComponent* GetContactWeapon() const { return ContactWeapon; }

	/** How far it looks for prey; its weapon alone would only see what it touches. */
	virtual float GetVehicleHighestWeaponRange() const override { return GetContact().HuntRangeCm; }

	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual FPDContact GetContact() const { return FPDContact(); }
	virtual void SetupWeapons(int32 OwningPlayer) override;

	/** @return Whether it may turn its bow to its target now. Never during a move the player ordered. */
	virtual bool GetMayTurnToTarget();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Purple Death")
	TObjectPtr<UPDContactWeaponComponent> ContactWeapon;

private:
	// Shows nothing: the weapon code measures from a mesh.
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> M_StabPoint;

	bool bM_TurnsBowToTarget = false;
	float M_SecondsToTurnCheck = 0.f;

	void OnStab(const FVector& WorldTarget);
	void UpdateTurnToTarget();
	/** @return Signed degrees from the bow to the target; 0 without one. */
	float GetYawToTarget();
};
