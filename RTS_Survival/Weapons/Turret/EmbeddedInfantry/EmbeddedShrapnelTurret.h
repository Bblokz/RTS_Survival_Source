// Copyright (C) 2020-2026 Bas Blokzijl - All rights reserved.
#pragma once

#include "EmbeddedInfantryTurret.h"
#include "EmbeddedShrapnelTurret.generated.h"

class UInstancedStaticMeshComponent;
class UShrapnelWeaponState;

/** @brief Research-only Scavenger station. The host supplies ownership, visibility and lifetime. */
UCLASS()
class RTS_SURVIVAL_API AEmbeddedShrapnelTurret : public AEmbeddedInfantryTurret
{
	GENERATED_BODY()
public:
	AEmbeddedShrapnelTurret();
	void Launch(UShrapnelWeaponState& State);
	void RecordImpact(const FVector& End, bool bHit, bool bMetal);

protected:
	virtual void BeginPlay() override;
	virtual void UpdateTargetPitchCPP(float NewPitch) override;
	virtual FTransform GetTurretTransform() const override;

private:
	bool GetIsValidStation() const;
	void FinishFlash();

	UPROPERTY()
	TObjectPtr<UInstancedStaticMeshComponent> M_Trails;

	FTimerHandle M_FlashTimer;
	FVector M_Start = FVector::ZeroVector;
};
