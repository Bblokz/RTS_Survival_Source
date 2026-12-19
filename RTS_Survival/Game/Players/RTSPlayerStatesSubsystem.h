// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTSMatchSlots.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "Subsystems/WorldSubsystem.h"

#include "RTSPlayerStatesSubsystem.generated.h"

class ACPPController;
class AController;
class APlayerController;

/**
 * @brief Knows which controller holds the state (resources, technologies) of which player slot.
 * A player's state lives in the components of its own controller; this is the table from owner index to that
 * controller. Player 1 needs no entry: without one it is the first player controller, as it always was.
 * In co-op each human keeps its slot through disconnect and must bind explicitly.
 * Game thread only.
 */
UCLASS()
class URTSPlayerStatesSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void OnWorldComponentsUpdated(UWorld& World) override;
	virtual void Deinitialize() override;
	static FRTSMatchSlots* Match(const UWorld* World);
	/** @brief Publish the frozen table only after the normal game world reset.
	 * @param Slots Locally validated table.
	 * @param Generation Connection generation from S1.
	 * @return World registration token, zero on conflict.
	 */
	uint64 InstallMatch(FRTSMatchSlots&& Slots, uint32 Generation);
	void ReleaseMatch(uint64 Token);
	bool OwnsMatch(uint64 Token) const { return Token && Token == M_Token; }
	/** @brief Bind a seat even when a test spectator has no gameplay managers.
	 * @param Player Admitted seat.
	 * @param Controller Endpoint in this world.
	 * @param Generation Monotonic generation of this admission.
	 * @return False for stale or duplicate bindings.
	 */
	bool Admit(int32 Player, APlayerController& Controller, uint32 Generation);
	void Depart(const AController& Exiting);
	bool ActivateMatch();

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
	TUniquePtr<FRTSMatchSlots> M_Match;
	uint64 M_Token = 0;
	FDelegateHandle M_PhysicsCreated;
	FDelegateHandle M_RenderDirty;
	FDelegateHandle M_ChildSpawn;
	UPROPERTY()
	TWeakObjectPtr<APlayerController> M_Endpoints[RTSPlayers::PlayerArraySize];

	UPROPERTY()
	// Index = owner index. An unset entry means: not registered.
	TWeakObjectPtr<ACPPController> M_ControllerOfPlayer[RTSPlayers::PlayerArraySize];

	bool GetIsValidSlot(int32 Player) const;
	ACPPController* GetRegisteredController(int32 Player) const;
};
