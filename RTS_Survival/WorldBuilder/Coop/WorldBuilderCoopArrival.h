// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Game/Coop/Players/Arrival/CoopArrivalDirector.h"

class UWorldBuilderTerrain;
struct FWorldBuilderMapHeader;
struct FWorldBuilderStart;

/** @brief Makes the arrival places of both players of a co-op match from the start positions of a custom map. */
namespace WorldBuilderCoopArrival
{
	constexpr int32 Players = 2;
	constexpr int32 CrystalsPerPlayer = 2;
	// A harvester is not sent farther than this, or it would drive into the base of the other player.
	constexpr double CrystalRangeCm = 12000.0;

	/**
	 * @brief Gives as many harvesters as possible a crystal of their own, so that the longest drive is as short as it can be. The
	 * map check and the match both use it.
	 * @param Crystals Places of the Radixite crystals.
	 * @param Starts At least one start for each player.
	 * @return Two crystal indices for each player, player by player; INDEX_NONE where no crystal is in range.
	 */
	TArray<int32> ShareCrystals(const TArray<FVector2D>& Crystals, const TArray<FWorldBuilderStart>& Starts);

	/** @return The units that both players arrive with, loaded; null when the game does not have them. */
	UCoopBerlinArrival* LoadUnits();

	/**
	 * @brief Finds room around each start for the headquarters and the three columns that drive up to it.
	 * @param Terrain Ground of the map; the navmesh on it must be finished.
	 * @param Header Start 1 is the host, start 2 the guest.
	 * @param Units What the players arrive with.
	 * @param Objects The actors of the map; two Radixite crystals for each player are among them.
	 * @param OutAreas In the order of the players.
	 * @param OutError What is missing, for the log.
	 */
	bool MakeAreas(const UWorldBuilderTerrain& Terrain, const FWorldBuilderMapHeader& Header,
	               const UCoopBerlinArrival& Units,
	               const TArray<TWeakObjectPtr<AActor>>& Objects, TArray<FCoopStartArea>& OutAreas, FString& OutError);
}
