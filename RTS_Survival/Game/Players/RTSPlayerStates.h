// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTSPlayers.h"

enum class ERTSFaction : uint8;
class ACPPController;
class UPlayerResourceManager;
class UPlayerTechManager;

/**
 * @brief Finds the state that belongs to one player: its controller, resources and technologies.
 * Gameplay code that acts for the owner of a unit (a trainer paying, a harvester delivering, a technology check)
 * asks here with the owning player, instead of taking whatever the first player controller holds.
 * Only players driven by a person have this state; AI players and the neutral owner get null.
 * The local viewer (the player this machine shows the HUD, fog and camera for) is a separate question: UI,
 * camera and take-over code keep using FRTS_Statics::GetRTSController.
 * Game thread only.
 */
class FRTSPlayerStates
{
public:
	static inline int32 NetworkWorlds = 0;
	/** @return The player this machine shows: the one whose HUD, fog picture, selection and voice lines are local. */
	static FORCEINLINE int32 GetLocalPlayer(const UObject* WorldContextObject)
	{
		return NetworkWorlds ? GetLocalPlayerInMatch(WorldContextObject) : RTSPlayers::HumanPlayer;
	}
	static int32 GetLocalPlayerInMatch(const UObject* WorldContextObject);

	/** @return Whether this owner is the player this machine shows. */
	static FORCEINLINE bool IsLocalPlayer(const UObject* WorldContextObject, const int32 Player)
	{
		return Player == GetLocalPlayer(WorldContextObject);
	}

	/** @brief Keep selection and spending separate from relation and viewer identity.
	 * @param Driver Controller receiving the input or issuing the order.
	 * @param Owner Exact player whose assets the action would affect.
	 * @return True for an active owner or an explicit takeover grant.
	 */
	static FORCEINLINE bool CanControl(const ACPPController* Driver, int32 Owner)
	{
		return FRTSPlayers::HasMatchRoles() ? CanControlInMatch(Driver, Owner) : Owner == RTSPlayers::HumanPlayer;
	}
	/** @brief Allow a visible teammate's panel without granting command rights.
	 * @param Driver Controller receiving the click.
	 * @param Owner Exact seat of the unit under the cursor.
	 * @return Whether the relationship permits inspection.
	 */
	static bool CanInspect(const ACPPController* Driver, int32 Owner);
	static uint8 SelectionMask(const ACPPController* Driver);
	static bool CanControlInMatch(const ACPPController* Driver, int32 Owner);
	static FORCEINLINE bool CanLocalControl(const UObject* Context, int32 Owner)
	{
		return FRTSPlayers::HasMatchRoles() ? CanLocalControlInMatch(Context, Owner) : Owner == RTSPlayers::HumanPlayer;
	}
	static bool CanLocalControlInMatch(const UObject* Context, int32 Owner);
	static ERTSFaction FactionFor(const UObject* Context, int32 Owner);

	/** @return Whether this player has resources and technologies of its own. False for AI and neutral owners. */
	static bool HasPlayerState(const UObject* WorldContextObject, int32 Player);

	/** @return The valid controller of this player, or null when the player has none in this world. */
	static ACPPController* GetControllerOfPlayer(const UObject* WorldContextObject, int32 Player);

	/** @return The valid resource manager of this player, or null when the player has no resources of its own. */
	static UPlayerResourceManager* GetResourceManagerOfPlayer(const UObject* WorldContextObject, int32 Player);

	/** @return The valid technology manager of this player, or null when the player has no technologies of its own. */
	static UPlayerTechManager* GetTechManagerOfPlayer(const UObject* WorldContextObject, int32 Player);
};
