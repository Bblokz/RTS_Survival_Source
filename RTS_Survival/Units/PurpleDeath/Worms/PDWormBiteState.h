// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Units/PurpleDeath/Play/WeaponStateSting.h"
#include "PDWormBiteState.generated.h"

class UPDWormBiteComponent;

/**
 * @brief A sting that takes time to arrive: the worm draws back and strikes first, and the hit lands with its mouth, on
 * the host and on clients. What has moved out of reach by then is missed.
 */
UCLASS()
class UPDWormBiteState : public UWeaponStateSting
{
	GENERATED_BODY()

public:
	/**
	 * @param Mouth Knows what it aims at and whether that is still within reach.
	 * @param WindUpSeconds From the start of the strike to the hit; 0 hits at once.
	 */
	void InitBite(UPDWormBiteComponent& Mouth, float WindUpSeconds);

	/** Forgets a strike that has not landed yet. */
	void CancelBite();

	/** Told when the strike starts. OnStab is told when it lands. */
	FOnStingStab OnWindUp;

protected:
	virtual void FireWeaponSystem() override;

private:
	UPROPERTY()
	TWeakObjectPtr<UPDWormBiteComponent> M_Mouth;

	FTimerHandle M_HitTimer;
	float M_WindUpSeconds = 0.f;

	void LandBite(const FVector& Goal, bool bIsReplay);
};
