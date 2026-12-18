// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "Subsystems/WorldSubsystem.h"

#include "RTSPlayerStatesSubsystem.generated.h"

class ACPPController;

/**
 * @brief Knows which controller holds the state (resources, technologies) of which player slot.
 * A player's state lives in the components of its own controller; this is the table from owner index to that
 * controller. Player 1 needs no entry: without one it is the first player controller, as it always was.
 * Any other player has state only once its controller is registered here.
 * Game thread only.
 */
UCLASS()
class URTSPlayerStatesSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	/**
	 * @brief Gives a player slot the controller that holds its state.
	 * @param Player Owner index 1..MaxPlayers.
	 * @param Controller The controller driven by the person in that slot.
	 * @return False when the slot or the controller is invalid; nothing is stored then.
	 */
	bool RegisterPlayerController(int32 Player, ACPPController* Controller);

	/** @brief Takes the controller away from a slot; the slot then has no state (player 1: the first controller). */
	void UnregisterPlayer(int32 Player);

	/** @return Whether this slot has resources and technologies of its own. */
	bool HasPlayerState(int32 Player) const;

	/** @return The valid controller that holds this slot's state, or null. */
	ACPPController* GetControllerOfPlayer(int32 Player) const;

	/** @return The slot this controller holds the state of, or INDEX_NONE. */
	int32 GetRegisteredSlot(const ACPPController* Controller) const;
	int32 GetPlayerOfController(const ACPPController* Controller) const;

private:
	// Index = owner index. An unset entry means: not registered.
	TWeakObjectPtr<ACPPController> M_ControllerOfPlayer[RTSPlayers::MaxPlayers + 1];

	bool GetIsValidSlot(int32 Player) const;
	ACPPController* GetRegisteredController(int32 Player) const;
};
