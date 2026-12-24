// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Behaviours/Derived/BehaviourSquadMovement/BehaviourSquadMovement.h"

#include "BehSquadChilled.generated.h"

/** @brief A squad walking through a cold spray: it moves slower for some seconds; every spray hit restarts it. */
UCLASS()
class UBehSquadChilled : public UBehaviourSquadMovement
{
	GENERATED_BODY()

public:
	UBehSquadChilled();
};
