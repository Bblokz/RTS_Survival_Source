// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "PDCloudComponent.h"
#include "PDFloater.h"
#include "PDCloud.generated.h"

/** What share of the damage a cloud feels; the numbers are in PDUnitNumbers.h. */
struct FPDCloudWeakness
{
	float Fire = 1.f;
	// Shells that burst in it, grenades, mines.
	float Blast = 1.f;
	// Whatever flies through it: bullets and the shells themselves.
	float Direct = 1.f;
};

namespace PDClouds
{
	/** @return The share for this hit. @param DamageCauser Weapons that shoot name nobody here, explosions do. */
	RTS_SURVIVAL_API float GetShareFelt(const FPDCloudWeakness& Weakness, const FDamageEvent& DamageEvent,
	                                    const AActor* DamageCauser);
}

/**
 * @brief A swarm or a fog as one unit: many small bodies that float over the ground, soldiers and walls. Bullets go
 * through it, fire and explosions hurt it. It has an invisible ball that weapons aim at, and dies by thinning out.
 * @note Setup in Blueprint: as APDVehicle; TrackMesh is the ball SK_PD_CloudBody, Cloud the mesh of the cloud.
 */
UCLASS(Abstract)
class RTS_SURVIVAL_API APDCloud : public APDFloater
{
	GENERATED_BODY()

public:
	APDCloud(const FObjectInitializer& ObjectInitializer);

	virtual void Tick(float DeltaSeconds) override;
	virtual float TakeDamage(float DamageAmount, FDamageEvent const& DamageEvent, AController* EventInstigator,
	                         AActor* DamageCauser) override;

	UPDCloudComponent* GetCloud() const { return Cloud; }

protected:
	virtual void BeginPlay_SetupNativeVehicle() override;
	virtual FPDCorpse GetCorpse() const override;
	virtual void PlayDeathPose(const FVector& Push) override;

	virtual FPDCloudLook GetLook() const { return FPDCloudLook(); }
	virtual FPDCloudWeakness GetWeakness() const { return FPDCloudWeakness(); }
	/** @return Ground under what it eats now, on every machine. */
	virtual TOptional<FVector> FindVictim() const { return {}; }

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Purple Death")
	TObjectPtr<UPDCloudComponent> Cloud;
};
