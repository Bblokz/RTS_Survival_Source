// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
// First: the project headers below use engine types they do not include.
#include "RTS_Survival/Missions/Velbert/VelbertEngine.h"
#include "RTS_Survival/Enemy/MissionPlacement/EnemyPlacementTypes.h"
#include "RTS_Survival/Missions/Velbert/Enemy/VelbertEnemyRules.h"
#include "RTS_Survival/Missions/Velbert/Rules/VelbertTypes.h"

class AVelbertDirector;
enum class ESkirmishOrderResult : uint8;

enum class EVelbertFighterPhase : uint8
{
	// Not asked for yet.
	Waiting,
	// Asked for, still loading.
	Arriving,
	Marching,
	// At its post, or attacking what stands there.
	Holding,
	Gone
};

/** One unit of a group. */
struct FVelbertFighter
{
	FEnemyPlacementUnit Kind;
	TWeakObjectPtr<AActor> Unit;
	EVelbertFighterPhase Phase = EVelbertFighterPhase::Waiting;
	FVector Post = FVector::ZeroVector;
	// Set for a fixed post; a place in the ring has no facing.
	TOptional<float> PostYaw;
	// Orders back to the post and turns that did not help, since the last fight.
	int32 ReturnTries = 0;
	int32 TurnTries = 0;
	// What is left to drive; the last point is the post.
	TArray<FVector> Way;
	int32 NextPoint = 0;
	FVelbertProgress Progress;
	float UntilOrder = 0.f;
	bool bNeedsOrder = true;
	int32 SpawnTries = 0;
	// So a unit that is refused again and again writes one line.
	TOptional<ESkirmishOrderResult> LastRefusal;

	bool GetIsComing() const { return Phase == EVelbertFighterPhase::Waiting || Phase == EVelbertFighterPhase::Arriving; }
	bool GetIsOnMap() const { return Phase == EVelbertFighterPhase::Marching || Phase == EVelbertFighterPhase::Holding; }
};

enum class EVelbertGroupJob : uint8
{
	// Guards its place.
	Garrison,
	// Drives into the ring of a lie and fights the player and the dummies there.
	Lie,
	// Drives to the workshop and goes for the mills, then for the headquarters.
	Workshop,
	// Drives to the headquarters of the player and attacks it.
	Headquarters,
	// Goes home: fights nobody and vanishes as soon as nobody sees it.
	Leave
};

/** Units of Shield with one job. */
struct FVelbertGroup
{
	int32 Id = 0;
	// Layout point of a garrison, else the path.
	FName Name;
	// Its row of fixed places in DA_Velbert_Forces; no such row = the ring.
	FName PostList;
	EVelbertGroupJob Job = EVelbertGroupJob::Garrison;
	// Index of the lie it attacks.
	int32 Lie = INDEX_NONE;
	// Ground points from the start to the place; empty for a garrison.
	TArray<FVector> Path;
	FVector Place = FVector::ZeroVector;
	float Yaw = 0.f;
	bool bIsDiggingIn = false;
	// Its units appear at their posts instead of at the start of the path.
	bool bIsThereAlready = false;
	// Comes even when the map is full.
	bool bMustCome = false;
	TArray<FVelbertFighter> Fighters;

	bool GetIsGone() const;
	int32 CountOnMap() const;
	/** @return Units on the map, loading or still to come. */
	int32 CountAll() const;
};

/** @brief Orders of the Shield groups: marching over a path, attacking, digging in, returning after a chase, going home. */
namespace VelbertGroups
{
	/** @brief Fills the group with units on its fixed posts, the rest round its place. */
	void Fill(const AVelbertDirector& Director, FVelbertGroup& Group, const TArray<FEnemyPlacementUnit>& Units, double Spread);

	/**
	 * @brief Gives a group a new job at a new place and lets it march there over the navmesh. Units that are still to come
	 * appear at the start of the old path.
	 */
	void March(const AVelbertDirector& Director, FVelbertGroup& Group, EVelbertGroupJob Job, const FVector& Place, double Spread);

	/** @return Where a unit of the group appears. */
	FVector GetSpawnPlace(const AVelbertDirector& Director, const FVelbertGroup& Group, int32 Fighter);
	float GetSpawnYaw(const FVelbertGroup& Group, int32 Fighter);

	/** @brief Takes over a unit that just appeared. */
	void Welcome(FVelbertGroup& Group, FVelbertFighter& Fighter, AActor& Unit);

	void Step(const AVelbertDirector& Director, FVelbertGroup& Group, float Seconds);
	/** @brief Takes every unit of the group off the map; units still loading are removed when they appear. */
	void Remove(FVelbertGroup& Group);
}
