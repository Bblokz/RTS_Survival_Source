// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "PDDrillTouch.h"
#include "PDWorm.h"
#include "PDRootRunner.generated.h"

/**
 * @brief The Root Runner: a fast corkscrew that drills forward through the ground and into the side of a vehicle for as
 * long as its bow is against it. It hurts only while its mouth is really there.
 * @note Setup in Blueprint: as APDWorm, anim class UPDWormScrewAnimInstance.
 */
UCLASS()
class RTS_SURVIVAL_API APDRootRunner : public APDWorm
{
	GENERATED_BODY()

public:
	APDRootRunner(const FObjectInitializer& ObjectInitializer);

	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual FPDHull GetHull() const override;
	virtual FPDWormBite GetBiteNumbers() const override;
	virtual float GetHuntRange() const override;
	virtual void OnBiteStrikes(const FVector& WorldTarget) override;

private:
	bool bM_TurnsBowToTarget = false;
	float M_SecondsToTurnCheck = 0.f;

	// Every machine looks at its own body: the host for the damage, a guest for the sparks.
	FPDDrillTouch M_Touch;
	FVector M_DrillPlace = FVector::ZeroVector;
	// Until its body stops drilling.
	float M_DrillSeconds = 0.f;
	float M_SecondsSinceTouchCheck = 0.f;

	void UpdateTouch(float DeltaSeconds);
	/** @return From its mouth to what it drills in. */
	float GetGapOfMouth() const;

	/** @brief Whoever stands beside its prey turns the bow to it on the spot. Never during a move the player ordered. */
	void UpdateTurnToTarget();
	/** @return Signed degrees from the bow to the target of the drill. */
	float GetYawToTarget() const;
};
