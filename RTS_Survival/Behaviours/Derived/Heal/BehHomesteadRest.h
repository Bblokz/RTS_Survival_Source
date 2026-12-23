// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Behaviours/Behaviour.h"

#include "BehHomesteadRest.generated.h"

/**
 * @brief Garrison behaviour of the Homestead KV-1: soldiers riding in its stalls slowly recover. Set on the vehicle's
 * UCargo as GarrisonBehaviour, which adds it to each squad inside and removes it when the squad leaves.
 * @note UTickingHealBehaviour heals its owner's own health component; a squad controller's is only the sum of its men.
 */
UCLASS()
class UBehHomesteadRest : public UBehaviour
{
	GENERATED_BODY()

public:
	UBehHomesteadRest();
	virtual void OnTick(const float DeltaTime) override;

private:
	UPROPERTY(EditDefaultsOnly, Category="Homestead", meta=(ClampMin="0.0"))
	float M_HealPerSecondPerSoldier = 2.f;
};
