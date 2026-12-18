// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

class AActor;
struct FRTSNetMapActorKey;
class UWorld;

/**
 * @brief Reads the world for the two-process net smoke test (-NetSmokeHost / -NetSmokeClient): which units exist,
 * where they came from and what state they are in. The host and the client read their own world with the same
 * code, so the two logs can be compared line by line.
 */
namespace RTSNetSmoke
{
	/** Where this process got an actor from. */
	enum class EActorOrigin : uint8
	{
		// Loaded with the map and simulated by this process itself. On a client: a second copy of the host's actor
		// (a map actor that does not replicate).
		MapPlaced,
		// Driven by the host (client only): the actor arrived through replication, or is a replicated map actor.
		Replicated,
		// Spawned by this process itself at runtime. On a client the host knows nothing of it.
		Local,
		Count
	};

	enum class EUnitKind : uint8
	{
		Vehicle,
		Building,
		Aircraft,
		Soldier,
		Squad,
		Bxp,
		Other,
		Count
	};

	const TCHAR* GetOriginName(EActorOrigin Origin);
	/** @return The key of a map actor as every line of the test writes it; the same in both processes. */
	FString GetKeyOfMapActor(const FRTSNetMapActorKey& Key);
	/** @return Where this process got the actor from. */
	EActorOrigin GetActorOrigin(const AActor& Actor);
	const TCHAR* GetKindName(EUnitKind Kind);

	/** One unit as this process sees it. */
	struct FUnitRow
	{
		// "M:<actor name>" for a map actor ("M:<level package>|<actor name>" outside the persistent level), "N:<net id>" for an actor that arrived through replication (or that the
		// host has sent), "L:<class>#<n>" for an actor only this process knows. M and N keys are the same in both
		// processes; L keys are not.
		FString Key;
		FString ClassName;
		EUnitKind Kind = EUnitKind::Other;
		EActorOrigin Origin = EActorOrigin::Local;
		int32 Owner = INDEX_NONE;
		FVector Location = FVector::ZeroVector;
		float Yaw = 0.f;
		float Speed = 0.f;
		// -1 without a health component.
		float Health = -1.f;
		// Squads only: soldiers the squad controller holds; -1 for every other kind.
		int32 Soldiers = INDEX_NONE;
		bool bIsAlive = false;
		bool bIsHidden = false;
		bool bHasController = false;
		// The host sends this actor (host) or the actor is marked as replicating (client).
		bool bReplicates = false;
		// Part of the sample both processes log every second.
		bool bIsSampled = false;
	};

	struct FOwnerCounts
	{
		int32 PerKind[static_cast<int32>(EUnitKind::Count)] = {};
	};

	/** Everything one digest logs. */
	struct FWorldDigest
	{
		TArray<FUnitRow> Units;
		// Owner index -> units of that owner per kind; sorted by owner.
		TMap<int32, FOwnerCounts> CountsPerOwner;
		int32 UnitsPerOrigin[static_cast<int32>(EActorOrigin::Count)] = {};
		int32 Actors = 0;
		int32 Pawns = 0;
		int32 PossessedPawns = 0;
		int32 AIControllers = 0;
		bool bHasNavigationSystem = false;
	};

	struct FClassCounts
	{
		int32 PerOrigin[static_cast<int32>(EActorOrigin::Count)] = {};
		int32 Replicating = 0;
	};

	/**
	 * @brief Reads every unit of the world.
	 * @param World The world of this process.
	 * @param SampleDivisor A unit with an M or N key is in the sample when the checksum of its key is a multiple
	 * of this; 1 samples all of them. The same value in both processes gives the same sample.
	 * @param OutDigest Units sorted by key.
	 */
	void ReadWorld(UWorld& World, int32 SampleDivisor, FWorldDigest& OutDigest);

	/** @brief Counts every actor of the world by class and origin; sorted by class name. */
	void CountActorsByClass(UWorld& World, TMap<FString, FClassCounts>& OutCounts);
}

#endif // RTS_WITH_MAP_TESTS
