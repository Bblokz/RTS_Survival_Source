// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingOptions/TrainingOptions.h"

#include "EnemyDirectorPlayersSubsystem.generated.h"

enum class EEnemyDirector : uint8;

/**
 * @brief Remembers which enemy director each AI player plays, so one shared async spawner can give two Soviet AIs of
 * one match different unit classes. Skirmish AI controllers register their director when configured; spawn calls that
 * name a player (ARTSAsyncSpawner::AsyncSpawnOptionForPlayer) look the class up here before the spawner's own map.
 * A player that never registered plays Shield: no replacements, the spawner map decides.
 */
UCLASS()
class RTS_SURVIVAL_API UEnemyDirectorPlayersSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	/**
	 * @brief Sets the director of an AI player and caches its replacement classes from the overrides asset.
	 * @param Player The AI player.
	 * @param EnemyDirector Shield clears the player's replacements.
	 */
	void SetPlayerEnemyDirector(const int32 Player, const EEnemyDirector EnemyDirector);

	/** @return The registered director of the player; Shield when it never registered. */
	EEnemyDirector GetPlayerEnemyDirector(const int32 Player) const;

	/** @return The replacement class this player's director uses for the option, or a null soft pointer. */
	TSoftClassPtr<AActor> FindPlayerDirectorUnitClass(const int32 Player, const FTrainingOption& TrainingOption) const;

private:
	struct FPlayerEnemyDirector
	{
		EEnemyDirector Director;
		TMap<FTrainingOption, TSoftClassPtr<AActor>> UnitClasses;
	};

	// Only players with a director other than Shield have an entry.
	TMap<int32, FPlayerEnemyDirector> M_PlayerDirectors;
};
