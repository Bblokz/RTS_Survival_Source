// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "RTS_Survival/WorldCampaign/EnemyTurn/WorldEnemyPersonality.h"
#include "WorldEnemyPersonalitySettings.generated.h"

/**
 * @brief The enemy commanders the campaign map can be played against, and which one is active.
 * Project Settings > Game > World Campaign Enemy Personalities, or
 * [/Script/RTS_Survival.WorldEnemyPersonalitySettings] in DefaultGame.ini. To try one out without editing files:
 * start the game with -WorldEnemyPersonality=<PersonalityId>.
 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "World Campaign Enemy Personalities"))
class RTS_SURVIVAL_API UWorldEnemyPersonalitySettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UWorldEnemyPersonalitySettings();

	virtual FName GetCategoryName() const override { return TEXT("Game"); }

	static const UWorldEnemyPersonalitySettings* Get() { return GetDefault<UWorldEnemyPersonalitySettings>(); }

	UPROPERTY(EditAnywhere, Config, BlueprintReadOnly, Category = "Personalities")
	TArray<FWorldEnemyPersonality> Personalities;

	/** Personality of every campaign while bPickPersonalityBySeed is off. */
	UPROPERTY(EditAnywhere, Config, BlueprintReadOnly, Category = "Personalities")
	FName DefaultPersonalityId;

	/** On = a new campaign's seed picks one of the personalities; off = DefaultPersonalityId. */
	UPROPERTY(EditAnywhere, Config, BlueprintReadOnly, Category = "Personalities")
	bool bPickPersonalityBySeed;

	/** @return The personality with this id, or nullptr when no entry has it. */
	const FWorldEnemyPersonality* FindPersonality(FName PersonalityId) const;

	/**
	 * @brief The personality a new campaign starts with: the command line's, else the seed's pick or the default.
	 * @param CampaignSeed Seed of the campaign.
	 * @return An id of the list, or NAME_None when the list is empty.
	 */
	FName ChoosePersonalityIdForCampaign(int32 CampaignSeed) const;

	/**
	 * @brief The personality to play a saved id with; an id that no longer exists falls back to the default and
	 * then to plain numbers, so a campaign never loses its enemy.
	 */
	FWorldEnemyPersonality GetPersonalityOrDefault(FName PersonalityId) const;
};
