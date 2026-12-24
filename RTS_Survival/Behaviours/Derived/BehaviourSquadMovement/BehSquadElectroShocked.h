// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "BehaviourSquadMovement.h"

#include "BehSquadElectroShocked.generated.h"

/** @brief Infantry next to a charged electric armour (KV-5 "Kontur") walks slowly; it ends shortly after leaving. */
UCLASS()
class UBehSquadElectroShocked : public UBehaviourSquadMovement
{
	GENERATED_BODY()

public:
	UBehSquadElectroShocked();

	/**
	 * @brief Puts the shock on the soldier's squad, or refreshes it. Squads in cargo or on parachutes are left alone.
	 * @return True when the squad is shocked now.
	 */
	static bool ShockSquadOf(ASquadUnit& Soldier);
};
