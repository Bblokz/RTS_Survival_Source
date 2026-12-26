// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"

#include "ShieldRailPlayerHQComponent.generated.h"

class ANomadicVehicle;

/**
 * @brief Makes the Soviet HQ truck the start of the player's rail base: where it unfolds the base gets its first platform, and
 * from then on it stays there, since the track starts in its hall.
 */
UCLASS(ClassGroup = (Custom))
class UShieldRailPlayerHQComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	/** @brief Adds the component to an HQ truck of the player. */
	static void AddTo(ANomadicVehicle& Headquarters);
	/** @return Whether the vehicle is the HQ of a player's rail base that has started; it cannot pack up any more. */
	static bool GetIsRooted(const AActor* Actor);

private:
	bool bM_IsRooted = false;

	/** @brief The site is chosen: the base starts before the building rises, so that it rises as the shed. */
	void OnUnfolding();
	void OnUnfolded();
};
