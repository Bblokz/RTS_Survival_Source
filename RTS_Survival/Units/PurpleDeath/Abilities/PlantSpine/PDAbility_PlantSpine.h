// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Units/PurpleDeath/Abilities/Core/PDAbilityComponent.h"
#include "PDAbility_PlantSpine.generated.h"

class APDPlantedSpine;
class APDQuillWalker;
class UStaticMeshComponent;

/**
 * @brief Quill Walker: shoots a quill into the ground that becomes a temporary spine turret (APDPlantedSpine). One per
 * Walker: a new quill withers the spine that still stands.
 * @note Ticks only while the quill is in the air.
 */
UCLASS()
class RTS_SURVIVAL_API UPDAbility_PlantSpine : public UPDAbilityComponent
{
	GENERATED_BODY()

public:
	UPDAbility_PlantSpine();

	virtual EPDAbility GetAbility() const override { return EPDAbility::PlantSpine; }
	virtual EPDAbilityTarget GetTargeting() const override { return EPDAbilityTarget::Point; }
	virtual FText GetDisplayName() const override;
	virtual FText GetDescription() const override;
	virtual int32 GetCooldownSeconds() const override;
	virtual float GetRangeCm() const override;
	virtual bool CanActivate(const FVector& Point, const AActor* Target) const override;

	virtual void TickComponent(float DeltaTime, ELevelTick TickType,
	                           FActorComponentTickFunction* ThisTickFunction) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** @return The spine of this Walker that still exists, or null. */
	APDPlantedSpine* GetPlantedSpine() const;

	/** @return How long the quill flies to a place that far away. */
	static float GetFlightSeconds(float DistanceCm);
	/** @return Where the quill is after this share of its flight: an arc from Start to End. */
	static FVector GetFlightPlace(const FVector& Start, const FVector& End, float Share);

protected:
	virtual bool DoAbility(const FVector& Point, AActor* Target) override;

private:
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> M_FlyingQuill;

	TWeakObjectPtr<APDPlantedSpine> M_Spine;

	FVector M_FlightStart = FVector::ZeroVector;
	FVector M_FlightEnd = FVector::ZeroVector;
	float M_FlightSeconds = 0.f;
	float M_FlightAge = 0.f;
	bool bM_IsFlying = false;

	/** @return The ground at the point where a spine can stand: somewhere units can get to. */
	TOptional<FVector> FindPlantPlace(const FVector& Point) const;
	/** @return Where the quill leaves the Walker. */
	FVector GetLaunchPlace(const APDQuillWalker& Walker) const;
	void LaunchQuill(const APDQuillWalker& Walker, const FVector& Place);
	void MakeFlyingQuill();
	void PlayLegRecoil() const;
	void PlantSpine();
	void StopFlight();
	static UClass* GetSpineClass();
};
