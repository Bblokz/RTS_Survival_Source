// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

class ACPPController;

/** What the player controller and the description widget ask about IdPDAbility. */
namespace PDAbilityInput
{
	/**
	 * @brief The card button was pressed.
	 * @param Selected Every selected unit; those without this ability are skipped.
	 * @return Whether a second click for the target is needed.
	 */
	bool Press(const ACPPController& Controller, const TArray<AActor*>& Selected, int32 Subtype);

	/** The target click of a Point or Actor ability. The first selected unit that accepts does it. */
	void Click(const ACPPController& Controller, const TArray<AActor*>& Selected, AActor* ClickedActor,
	           const FVector& ClickedLocation);

	/** @return False when no selected unit has the ability, then the texts stay as they are. */
	bool CardText(const AActor* Primary, int32 Subtype, FText& OutTitle, FText& OutDescription);
}
