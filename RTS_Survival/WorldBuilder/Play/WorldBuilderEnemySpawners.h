// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Enemy/AirDrop/EnemyAirDrop.h"
#include "RTS_Survival/Enemy/EnemyWaves/WaveSpawner/EnemyWaveSpawner.h"

#include "WorldBuilderEnemySpawners.generated.h"

class UWorldBuilderCatalog;
enum class EWorldBuilderEnemyFaction : uint8;
struct FWorldBuilderGroup;

/**
 * @brief A patrol or one attack wave of a custom map: the game's wave spawner, set up from the map instead of by hand.
 * UWorldBuilderMissionSubsystem spawns another one for every repeat.
 */
UCLASS(NotPlaceable)
class AWorldBuilderWaveSpawner : public AEnemyWaveSpawner
{
	GENERATED_BODY()

public:
	/**
	 * @brief Call between the deferred spawn and FinishSpawning, with the actor at the place of the group.
	 * @param Group Patrol or attack wave.
	 * @param Catalog Tells which units the ids of the group stand for.
	 * @param RouteOffsets The route points on the ground, relative to the actor.
	 */
	void InitFromGroup(const FWorldBuilderGroup& Group, const UWorldBuilderCatalog& Catalog,
	                   const TArray<FVector>& RouteOffsets);
};

/** @brief One air drop of a custom map; UWorldBuilderMissionSubsystem spawns another one for every repeat. */
UCLASS(NotPlaceable)
class AWorldBuilderAirDrop : public AEnemyAirDrop
{
	GENERATED_BODY()

public:
	/** Call between the deferred spawn and FinishSpawning, with the actor at the landing place. */
	void InitFromGroup(const FWorldBuilderGroup& Group, const UWorldBuilderCatalog& Catalog, EWorldBuilderEnemyFaction Faction);
};
