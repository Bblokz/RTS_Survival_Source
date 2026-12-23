// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Behaviours/Behaviour.h"
#include "BehTrailLayer.generated.h"

class UTowedTrailLayerComponent;

/**
 * @brief Runs the owner's UTowedTrailLayerComponent while it is active: unfolds and lays on add, folds on removal.
 * Ends early once the load is used up. Because removal always folds the rig, expiry, death and EndPlay all clean up.
 * @note Applied through UApplyBehaviourAbilityComponent; set icon, texts and lifetime in the Blueprint child.
 */
UCLASS(Blueprintable)
class UBehTrailLayer : public UBehaviour
{
	GENERATED_BODY()

public:
	UBehTrailLayer();

protected:
	virtual void OnAdded(AActor* BehaviourOwner) override;
	virtual void OnRemoved(AActor* BehaviourOwner) override;
	virtual void OnTick(const float DeltaTime) override;

private:
	UPROPERTY()
	TWeakObjectPtr<UTowedTrailLayerComponent> M_TrailLayer;

	bool GetIsValidTrailLayer() const;
};
