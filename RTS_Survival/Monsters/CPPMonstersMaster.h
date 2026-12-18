// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/MasterObjects/HealthBase/HpCharacterObjectsMaster.h"

#include "CPPMonstersMaster.generated.h"

/**
 * 
 */
UCLASS()
class ACPPMonstersMaster : public ACharacterObjectsMaster
{
	GENERATED_BODY()

	ACPPMonstersMaster(const FObjectInitializer& ObjectInitializer);

	virtual void NetCopy_PlayDeath(const FRTSNetDeathLook& Look, float LateSeconds) override;
	virtual void UnitDies(const ERTSDeathType DeathType) override;
};
