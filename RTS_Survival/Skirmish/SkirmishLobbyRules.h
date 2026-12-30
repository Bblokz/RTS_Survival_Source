// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "SkirmishSetupTypes.h"

class USkirmishMapDefinition;

/** What the choices of the skirmish lobby do to its setup; kept apart from the screen so unit tests can reach it. */
namespace SkirmishLobbyRules
{
	// The choice for "nobody" in the list of AI armies.
	inline constexpr int32 NoAI = INDEX_NONE;

	/**
	 * @brief The setup for another map: the players and AI choices stay, teams and starts follow the new map.
	 * @param Old The setup of the map before.
	 * @param Map The picked map.
	 */
	RTS_SURVIVAL_API FSkirmishMatchSetup ChangeMap(const FSkirmishMatchSetup& Old, const USkirmishMapDefinition& Map);

	/**
	 * @brief Opens, closes or changes an AI player; the slot of the human never changes.
	 * @param Slot Lobby slot.
	 * @param Army An ESkirmishAIFaction, or NoAI to close the slot.
	 */
	RTS_SURVIVAL_API void SetAI(FSkirmishMatchSetup& Setup, int32 Slot, int32 Army);

	RTS_SURVIVAL_API void SetTeam(FSkirmishMatchSetup& Setup, int32 Slot, int32 Team, const USkirmishMapDefinition& Map);

	/**
	 * @brief Puts a slot on a start; the slot that had it takes the old start in return.
	 * @param Start Index of the start, or INDEX_NONE for a random one.
	 */
	RTS_SURVIVAL_API void SetStart(FSkirmishMatchSetup& Setup, int32 Slot, int32 Start, const USkirmishMapDefinition& Map);

	/** @return The slot that starts here, INDEX_NONE when it is free. */
	RTS_SURVIVAL_API int32 FindSlotOnStart(const FSkirmishMatchSetup& Setup, int32 Start);
}
