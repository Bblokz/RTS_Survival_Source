// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Units/SquadController.h"
#include "PDHuskSquad.generated.h"

/**
 * @brief Soldiers the growth walks. Orders, selection, weapons and co-op are those of any squad; they take no cover.
 * @note Setup in Blueprint: SquadUnitClasses = children of APDHuskSoldier.
 */
UCLASS()
class RTS_SURVIVAL_API APDHuskSquad : public ASquadController
{
	GENERATED_BODY()

protected:
	virtual void PostInitializeComponents() override;
	virtual void BeginPlay() override;
};
