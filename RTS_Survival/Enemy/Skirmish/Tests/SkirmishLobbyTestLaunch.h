#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

class USkirmishMapDefinition;
enum class ESkirmishPersonality : uint8;

#if RTS_WITH_MAP_TESTS
/**
 * @brief Shared start of the map tests that play a skirmish map the way the lobby does (-SkirmishReact,
 * -SkirmishBaseShowcase): find the map's lobby definition, store a 1v1 setup against a Soviet AI and reload the map.
 */
namespace SkirmishLobbyTestLaunch
{
	/**
	 * @param MapShortName The map's short name, as in SK_Domruine.
	 * @return The lobby list's definition of the map, else the DA_<Map>_Skirmish asset beside the map (a map taken out
	 * of the lobby list keeps it), else null: the map has no lobby setup.
	 */
	const USkirmishMapDefinition* FindMapDefinition(const FString& MapShortName);

	/**
	 * @brief Stores the map's default lobby setup with every AI slot a Soviet AI of the given personality on the
	 * Normal build focus, so the next load of the map plays it as a lobby match.
	 * @param WorldContext Any object of the running world.
	 * @param Definition The map's lobby definition.
	 * @param Personality Personality of every AI slot.
	 * @param OutMapPackageName Receives the long package name to open.
	 * @param bUseShieldRails Every AI is the Director of Shield (Rails) instead of the usual Soviet AI.
	 * @return False when the game instance is missing.
	 */
	bool TryStoreLobbySetup(const UObject& WorldContext, const USkirmishMapDefinition& Definition,
		ESkirmishPersonality Personality, FString& OutMapPackageName, bool bUseShieldRails = false);
}
#endif
