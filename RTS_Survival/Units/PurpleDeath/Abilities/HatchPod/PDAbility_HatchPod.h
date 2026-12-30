// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Units/PurpleDeath/Abilities/Core/PDAbilityComponent.h"
#include "PDAbility_HatchPod.generated.h"

class APDMortarBloom;

/** Asks for the walkable ground at a place; unset when there is none. */
using FPDHatchGround = TFunctionRef<TOptional<FVector>(const FVector& Place)>;

/**
 * @brief The Mortar Bloom swaps a hatch pod into its tube: it stops, plants its legs, holds its normal pods back, lobs
 * the hatch pod at the clicked place and two weak Crawlers climb out where it lands (see APDHatchPod).
 * A new order before the pod has left calls the throw off.
 */
UCLASS()
class RTS_SURVIVAL_API UPDAbility_HatchPod : public UPDAbilityComponent
{
	GENERATED_BODY()

public:
	virtual EPDAbility GetAbility() const override { return EPDAbility::HatchPod; }
	virtual EPDAbilityTarget GetTargeting() const override { return EPDAbilityTarget::Point; }
	virtual FText GetDisplayName() const override;
	virtual FText GetDescription() const override;
	virtual int32 GetCooldownSeconds() const override;
	virtual float GetRangeCm() const override;
	virtual bool CanActivate(const FVector& Point, const AActor* Target) const override;

	/** @return Whether the place is outside the dead ground that the tube cannot lob into. */
	static bool GetIsFarEnough(const FVector& From, const FVector& To, float MinimumCm);

	/**
	 * @brief Where the pod may come down: the wanted place or the nearest one on rings round it, with walkable ground for
	 * both Crawlers (the second one climbs out a squad spacing further along X).
	 * @return Unset when there is no such ground near.
	 */
	static TOptional<FVector> ChooseLanding(const FVector& Wanted, float SecondCrawlerOffsetCm, FPDHatchGround Ground);

protected:
	virtual bool DoAbility(const FVector& Point, AActor* Target) override;
	virtual void OnDeactivated() override;

private:
	FTimerHandle M_ThrowTimer;
	FVector M_Landing = FVector::ZeroVector;
	// When the present stage (planting or throwing) began; negative while the legs are not planted yet.
	double M_StageStartSeconds = -1.0;
	double M_GiveUpSeconds = 0.0;
	bool bM_IsThrowing = false;

	UPROPERTY()
	TObjectPtr<UClass> M_PackClass;

	TOptional<FVector> FindLanding(const FVector& Wanted) const;
	void UpdateThrow();
	void UpdatePlanting(APDMortarBloom& Bloom, double Now);
	void StartThrow(APDMortarBloom& Bloom, double Now);
	void ReleasePod(APDMortarBloom& Bloom);
};
