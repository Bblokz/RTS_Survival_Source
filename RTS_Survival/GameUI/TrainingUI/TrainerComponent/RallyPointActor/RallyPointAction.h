// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

#include "RallyPointAction.generated.h"

class AActor;
enum class ECommandType : uint8;
enum class ERTSVerticalAnimatedIcon : uint8;

/**
 * @brief What a trainer's freshly trained units do at a rally point placed on a target instead of on the ground.
 * Units that cannot do the action walk to the rally point instead.
 */
UENUM()
enum class ERallyPointAction : uint8
{
	None,
	HarvestResource,
	PickupItem,
	Capture,
	Scavenge,
	ManTeamWeapon,
	EnterCargo
};

/**
 * @brief Shared by the controller (rally click), the hover icon, the rally marker icon and the trainer (spawn order),
 * so all four agree on which targets a rally point can act on.
 */
namespace FRallyPointActionHelpers
{
	/** @return The rally action for a decoded secondary-click command; None for commands a rally point only moves to. */
	ERallyPointAction GetActionForCommand(const ECommandType CommandType);

	/**
	 * @brief The command icon shown for the action, from the same catalog as the cursor icon.
	 * @param Action The rally action.
	 * @param Target The action's target; a metal resource gets the metal harvest icon.
	 * @return The icon to show; None for actions without one.
	 */
	ERTSVerticalAnimatedIcon GetIconForAction(const ERallyPointAction Action, const AActor* Target);

	/** @return The metal harvest icon for a metal resource, the general harvest icon for any other target. */
	ERTSVerticalAnimatedIcon GetHarvestIconForResource(const AActor* Resource);

	/** @return Whether the target can still be acted on; a used-up target turns the rally point back into a move. */
	bool GetIsTargetUsable(const ERallyPointAction Action, AActor* Target);

	/**
	 * @return Whether Actor is a trainer that can train now and has a rally point, so a secondary click moves that rally
	 * point; a trainer that only builds field defenses (the supply crane) has none.
	 */
	bool GetIsEnabledTrainer(AActor* Actor);

	/**
	 * @brief Gives a freshly trained unit the rally action when it is able to do it.
	 * @param Action The rally point's action.
	 * @param Target The rally point's target.
	 * @param Unit The trained unit (squad controller or pawn).
	 * @param FallbackLocation Where the unit walks if the order is refused after its queue was cleared.
	 * @return True when the unit got an order here; false leaves the unit's own spawn move untouched.
	 */
	bool TryIssueAction(const ERallyPointAction Action, AActor* Target, AActor* Unit, const FVector& FallbackLocation);
}
