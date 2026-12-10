// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "SkirmishSetupTypes.h"

#include "SkirmishLauncher.generated.h"

class USkirmishMapDefinition;

/**
 * @brief Main menu entry for skirmish: the lobby (map, start positions, opponents, teams), then the normal faction,
 * variant and difficulty screens, then the skirmish map, where USkirmishMatchSubsystem places every player.
 * Doc: Source/Docs/MainMenu/SkirmishLobby.md.
 */
UCLASS()
class RTS_SURVIVAL_API USkirmishLauncher : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** @brief The SKIRMISH button of the start menu: opens the skirmish lobby on top of the menu. */
	UFUNCTION(BlueprintCallable, Category = "Skirmish", meta = (WorldContext = "WorldContextObject"))
	static void OpenSkirmishSetup(const UObject* WorldContextObject);

	/**
	 * @brief Stores the setup on the game instance, turns on the variant selection and opens faction selection,
	 * which then travels to the skirmish map.
	 * @param Setup A setup that resolves on its map (see FSkirmishMatchSetup::Resolve).
	 * @return False (and nothing happens) when the setup cannot start.
	 */
	static bool LaunchSkirmish(const UObject* WorldContextObject, const FSkirmishMatchSetup& Setup);

	/** @return The maps listed in DA_SkirmishMaps, loaded. */
	static TArray<USkirmishMapDefinition*> GetSkirmishMaps();

	/** @return Short name of the faction selection level the pre-game flow passes through. */
	static FString GetFactionSelectionMapShortName();

private:
	/** @return The game instance's last setup when it still fits a listed map, else that map's default setup. */
	static FSkirmishMatchSetup GetLobbyStartSetup(const UObject* WorldContextObject,
	                                              const TArray<USkirmishMapDefinition*>& Maps);
};
