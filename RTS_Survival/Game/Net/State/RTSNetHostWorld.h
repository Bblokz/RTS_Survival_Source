// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "UObject/WeakObjectPtrTemplates.h"

class AActor;
class UWorld;
class UClass;
enum class EAllUnitType : uint8;
struct FRTSNetMapActorKey;
struct FSoftObjectPath;

/**
 * @brief What the host's state channel tells a client about the world beside units and squads: which actor
 * classes the match uses (so the client loads them before an actor of them arrives) and which actors of the map
 * are gone. The rules only; the records travel through FRTSNetHostWorldRecords.
 */
struct FRTSNetWorldRules
{
	/**
	 * @brief Whether the client is told when this actor is destroyed on the host: an actor with health that is
	 * no unit pawn (building expansion, standalone turret, dug-in wall) or a pickup, placed in the map and not
	 * replicated, so the client holds a copy of its own that no engine message ever removes. The client asks
	 * the same of its copy before it takes it out, so a message cannot remove anything else.
	 * Squads of the map go by the roster; props that break are the event stream's.
	 */
	static bool GetIsMapActorWhoseRemovalIsTold(const AActor& Actor);
	/** @return The same without the question of the level: a map actor of a kind whose removal is told. */
	static bool GetIsMapActorOfToldKind(const AActor& Actor);
	/**
	 * @return Whether this actor, on a connected client, leaves the world on the host's word: the engine
	 * replicates it, it is a host-driven copy, or it is a map actor whose removal is told. Code of the game that
	 * would destroy such an actor on a client leaves it standing: the host's word takes it away. Always false
	 * in a standalone game and on the host (one test of the world's net driver).
	 */
	static bool GetIsTakenAwayOnHostsWord(const AActor& Actor);
	/**
	 * @return Whether host and client know the actor's level by the same package name. Not so for a level
	 * instance whose actor was spawned during play and does not replicate (the survival maps' generated
	 * content): the engine names its package after an id each machine makes up for itself. Removals in such a
	 * level are not told.
	 */
	static bool GetIsInLevelNamedAlikeOnBothSides(const AActor& Actor);
	/**
	 * @return Whether the engine brings actors of that kind of unit to a client, so that naming their class
	 * ahead helps it: vehicles, aircraft and squads. Not a building expansion or a standalone turret, which a
	 * client never gets from the host and would load for nothing.
	 */
	static bool GetIsUnitTypeAClientReceives(EAllUnitType UnitType);
	/**
	 * @brief The class part of GetIsMapActorWhoseRemovalIsTold: an actor with health or a pickup, but not the
	 * selectable of an apartment building. That one stands for a building squads can be inside of; its end is
	 * the garrison code's to carry out on a client, not a removal's.
	 */
	static bool GetIsClassWhoseMapRemovalIsTold(const UClass& Class);
	/** @return The level and name both sides know a map actor by. */
	static FRTSNetMapActorKey MakeMapActorKey(const AActor& Actor);

	/**
	 * @brief The class path a client is told to load for an actor the host spawned during the match.
	 * @return False for an actor the client does not get from the engine, one that came with the map (its class
	 * was loaded with the map) and a native class (always loaded); OutClassPath is unset then.
	 */
	static bool TryGetClassToAnnounce(const AActor& Actor, FString& OutClassPath);
};

/**
 * @brief Tells every state channel of a world's host that a class is about to be used, before any actor of it
 * exists: the spawner calls it when it starts loading a unit class itself, which gives the client the same
 * head start. Costs one pointer test in a standalone game and on a client.
 */
struct FRTSNetClassUse
{
	static void NoteClassAboutToBeUsed(const UObject* WorldContextObject, const FSoftObjectPath& ClassPath,
	                                   EAllUnitType UnitType);
};

/**
 * @brief Host side: makes plain actors with health that are spawned during the match (building expansions,
 * standalone turrets, dug-in walls) replicated actors from outside, as the pawn registry does for pawns: always
 * relevant, a slow update rate, with their place (they are spawned at one place and set down at another) and
 * the engine's hidden flag. Only with -RTSNetPlainActors on the host: their classes carry no client gates of
 * their own for what replication does not bring along (owner, building state, attachments).
 */
class FRTSNetHostPlainActors
{
public:
	// Their properties change a few times in their life; the first update is forced.
	static constexpr float PlainActorNetUpdateFrequency = 1.f;

	/** @return Whether the host was started with -RTSNetPlainActors. */
	static bool GetIsEnabled();
	/** @return Whether the actor is of a kind this set-up is for and was spawned during the match. */
	static bool GetIsPlainActor(const AActor& Actor);

	/** @brief Sets the actor up when it is of the kind; one that is not initialized yet waits for SetUpPendingActors. */
	void AddActor(AActor* Actor);
	void AddAllOf(UWorld& World);
	/** @brief Call every frame: sets up the actors that were not initialized when they were added. */
	void SetUpPendingActors();
	int32 GetNumSetUp() const { return M_NumSetUp; }

private:
	/** @return False for an actor that is not initialized yet: the engine takes no change of replication from it. */
	bool TrySetUp(AActor& Actor);

	TArray<TWeakObjectPtr<AActor>> M_PendingSetUp;
	int32 M_NumSetUp = 0;
};
