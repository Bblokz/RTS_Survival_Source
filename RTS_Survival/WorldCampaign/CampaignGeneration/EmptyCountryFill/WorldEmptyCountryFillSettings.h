// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "RTS_Survival/Game/Difficulty/GameDifficulty.h"
#include "RTS_Survival/WorldCampaign/CampaignGeneration/Enums/Enum_MapEnemyItem.h"
#include "WorldEmptyCountryFillSettings.generated.h"

/**
 * @brief The enemy items dealt, in order, to the countries that got no target; shuffled per campaign seed.
 */
USTRUCT(BlueprintType)
struct FWorldEnemyItemRoulette
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Empty Countries")
	TArray<EMapEnemyItem> Items;
};

/**
 * @brief Settings for filling countries without a target with one enemy item each after a new campaign is
 * generated. Project Settings > Game > World Campaign Empty Countries, or [/Script/RTS_Survival.WorldEmptyCountryFillSettings]
 * in DefaultGame.ini.
 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "World Campaign Empty Countries"))
class RTS_SURVIVAL_API UWorldEmptyCountryFillSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UWorldEmptyCountryFillSettings();

	virtual FName GetCategoryName() const override { return TEXT("Game"); }

	static const UWorldEmptyCountryFillSettings* Get() { return GetDefault<UWorldEmptyCountryFillSettings>(); }

	/** Off = a country without a target stays empty, counts as liberated and has its build spots open. */
	UPROPERTY(EditAnywhere, Config, BlueprintReadOnly, Category = "Empty Countries")
	bool bFillEmptyCountries;

	/**
	 * A country without any anchor gets one made inside its shape, so it can hold the item; the road network then
	 * links it to the closest place. Off = such a country stays empty.
	 */
	UPROPERTY(EditAnywhere, Config, BlueprintReadOnly, Category = "Empty Countries")
	bool bMakeAnchorForCountryWithoutAnchors;

	// A difficulty without an entry, or with an empty one, uses the Normal roulette.
	UPROPERTY(EditAnywhere, Config, BlueprintReadOnly, Category = "Empty Countries")
	TMap<ERTSGameDifficulty, FWorldEnemyItemRoulette> RouletteByDifficulty;

	/** @return The authored roulette of a difficulty; the Normal one when the difficulty has none. */
	const TArray<EMapEnemyItem>& GetRouletteItems(ERTSGameDifficulty Difficulty) const;
};
