// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "RTS_Survival/Game/Difficulty/GameDifficulty.h"
#include "SkirmishSetupTypes.h"

#include "SkirmishLauncher.generated.h"

class USkirmishMapDefinition;

/**
 * @brief Main menu entry for skirmish: the lobby (map, starts, opponents and the player's army from the profile), then
 * the skirmish map, where USkirmishMatchSubsystem places every player.
 * Doc: Source/Docs/MainMenu/SkirmishLobby.md.
 */
UCLASS()
class USkirmishLauncher : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** @brief The SKIRMISH button of the start menu: opens the skirmish lobby on top of the menu. */
	UFUNCTION(BlueprintCallable, Category = "Skirmish", meta = (WorldContext = "WorldContextObject"))
	static void OpenSkirmishSetup(const UObject* WorldContextObject);

	/**
	 * @brief Stores the setup and the army of the player profile on the game instance and opens the skirmish map.
	 * @param Setup A setup that resolves on its map (see FSkirmishMatchSetup::Resolve).
	 * @param Difficulty Of the AI players.
	 * @param Balance How much vehicles endure.
	 * @return False (and nothing happens) when the setup cannot start.
	 */
	static bool LaunchSkirmish(const UObject* WorldContextObject, const FSkirmishMatchSetup& Setup,
	                           ERTSGameDifficulty Difficulty, ERTSVehicleBalance Balance);

	/** @brief The lobby again, after the one that was open to the LAN closed. Notice says why, when something went wrong. */
	static void ReopenSkirmishSetup(const UObject* WorldContextObject, const FText& Notice);

	/** @brief Keeps the choices for the next time the lobby opens, without starting a match. */
	static void RememberSetup(const UObject* WorldContextObject, const FSkirmishMatchSetup& Setup,
	                          ERTSGameDifficulty Difficulty, ERTSVehicleBalance Balance);

	/** @return The maps listed in DA_SkirmishMaps, loaded. */
	static TArray<USkirmishMapDefinition*> GetShippedMaps();
	/** @return Those, then the maps that the player made. */
	static TArray<USkirmishMapDefinition*> GetSkirmishMaps();

private:
	/** @return The game instance's last setup when it still fits a listed map, else that map's default setup. */
	static FSkirmishMatchSetup GetLobbyStartSetup(const UObject* WorldContextObject,
	                                              const TArray<USkirmishMapDefinition*>& Maps);
};
