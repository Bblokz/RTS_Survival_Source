// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "WorldBuilderOwner.h"

class UWorldBuilderCatalog;
enum class EWorldBuilderCategory : uint8;
enum class EWorldBuilderObjectiveKind : uint8;
struct FSkirmishResolvedPlayer;
struct FWorldBuilderDocument;
struct FWorldBuilderGroup;
struct FWorldBuilderObject;

/** The rules for placed buildings and units: whose they are in a match, how many there can be and what asks for them. */
namespace WorldBuilderOwnedObjects
{
	// For each owner. Squads and vehicles; the arrivals of a mission stop at 300 for a whole side, base included.
	inline constexpr int32 MaxUnits = 60;
	// For each owner. Buildings, expansions, pits, barriers and trenches; a wall around a base takes a lot of them.
	inline constexpr int32 MaxBuildings = 200;

	/** @return Whether it moves: tanks, vehicles, squads, crewed guns and aircraft. */
	bool GetIsUnit(EWorldBuilderCategory Category);

	/** @return The owner on this kind of map; None for scenery and for objects that are not in the catalog. */
	EWorldBuilderOwner GetOwner(const FWorldBuilderDocument& Document, const UWorldBuilderCatalog& Catalog,
	                            const FWorldBuilderObject& Object);
	/** @return Whose units a force has on this kind of map; there is only a second player in co-op. */
	EWorldBuilderOwner GetOwner(const FWorldBuilderDocument& Document, const FWorldBuilderGroup& Group);

	/**
	 * @brief Finds out who gets the things of an owner in a match.
	 * @param Owner One that the kind of map knows.
	 * @param Type The kind of map.
	 * @param Players Who starts where; only used for skirmish maps, where the lobby decides that.
	 * @return The player number, or INDEX_NONE when nobody starts at the place of this owner.
	 */
	int32 GetPlayer(EWorldBuilderOwner Owner, EWorldBuilderMapType Type, TConstArrayView<FSkirmishResolvedPlayer> Players);

	/** @return Whether a match can bring the object in: on a skirmish map, what belongs to a player without a start stays away. */
	bool GetCanAppear(const FWorldBuilderDocument& Document, const UWorldBuilderCatalog& Catalog, const FWorldBuilderObject& Object);

	/** @return For each object of the map whether it stands there in a match: not without a start for its owner or over the limits. */
	TBitArray<> FindAppearing(const FWorldBuilderDocument& Document, const UWorldBuilderCatalog& Catalog);

	/** @return Whether a trigger can wait for the end of this object, whoever owns it. */
	bool GetCanBeTarget(const FWorldBuilderDocument& Document, const UWorldBuilderCatalog& Catalog, int32 Key);
	/** @return Whether a trigger can give it an order: it is a unit of somebody. */
	bool GetTakesOrders(const FWorldBuilderDocument& Document, const UWorldBuilderCatalog& Catalog, int32 Key);
	/** @return Whether this kind of objective can ask for it: players destroy what the enemy owns and protect their own. */
	bool GetFitsObjective(const FWorldBuilderDocument& Document, const UWorldBuilderCatalog& Catalog, int32 Key,
	                      EWorldBuilderObjectiveKind Kind);

	/**
	 * @brief Lists what a match brings in: everything with an owner, up to the limits. What an objective names goes first.
	 * @param OutLeftOut How many are over the limits, by owner.
	 * @return Indices in the objects of the map, buildings first: units then stand beside them and not in them.
	 */
	TArray<int32> ListForMatch(const FWorldBuilderDocument& Document, const UWorldBuilderCatalog& Catalog,
	                           TMap<EWorldBuilderOwner, int32>& OutLeftOut);
}
