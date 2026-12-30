// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

class AActor;
class ANomadicVehicle;
class ARTSAsyncSpawner;
class UDataTable;
class USceneComponent;
struct FTrainingOption;

/** How a player who picked Shield (Rails) in the skirmish lobby starts a match. */
namespace ShieldRailPlayerStart
{
	/** @return Whether the player of this machine plays with a Shield rail base in this skirmish match. */
	bool GetPlaysShieldRails(const UObject* WorldContext);
	/**
	 * @brief The Blueprints of Soviet units belong to the enemy, so what a player of this side gets needs its owner told.
	 * @return The player to spawn for; INDEX_NONE for every other side, whose units keep the owner of their Blueprint.
	 */
	int32 GetSpawnOwnerOverride(const UObject* WorldContext);
	/** @return The Soviet HQ truck with everything a player's HQ needs; null when it could not be spawned. */
	ANomadicVehicle* SpawnHeadquarters(UWorld& World, const FVector& Location);
	TArray<FTrainingOption> GetStartingUnits();
	/** @brief Adds the pictures and texts to the shared tables that the menus and the building panel read; in memory only. */
	void AddMenuTexts();
	/** @return The table that the menu tiles read; null when it could not be loaded. */
	UDataTable* LoadSharedMenuTexts();
	/** @return The table that the panel of a selected building reads; null when it could not be loaded. */
	UDataTable* LoadSharedBuildingItems();
	/** @brief Lets the HQ plan the pits that only the Soviet AI dug so far. */
	void RegisterPits(ARTSAsyncSpawner& Spawner);
	/** @return Where units come out of a Soviet building; its forward is the way they leave. */
	USceneComponent* FindOrAddExit(AActor& Building);
}
