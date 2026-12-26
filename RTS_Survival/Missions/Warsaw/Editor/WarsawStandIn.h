// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RTS_Survival/Missions/Warsaw/State/WarsawStateful.h"
#include "WarsawStandIn.generated.h"

class UStaticMeshComponent;

/**
 * @brief Stands on the flat test map in the place of a silo, gate or yard whose real Blueprint does not exist yet, and
 * remembers the state the mission gives it. Its tag says which actor it plays.
 */
UCLASS()
class AWarsawStandIn : public AActor, public IWarsawStateful
{
	GENERATED_BODY()

public:
	AWarsawStandIn();

	virtual void SetWarsawState_Implementation(int32 State, bool bInstant) override;
	virtual int32 GetWarsawState_Implementation() const override;

private:
	// Only something to look at and click; it never blocks a unit.
	UPROPERTY(VisibleAnywhere, Category = "Warsaw")
	TObjectPtr<UStaticMeshComponent> M_Block;

	UPROPERTY(VisibleInstanceOnly, Category = "Warsaw")
	int32 M_State = 0;
};
