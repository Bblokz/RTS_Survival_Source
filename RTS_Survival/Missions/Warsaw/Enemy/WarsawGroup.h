// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
// First: the project headers below use engine types they do not include.
#include "RTS_Survival/Missions/Warsaw/WarsawEngine.h"
#include "RTS_Survival/Enemy/MissionPlacement/EnemyPlacementTypes.h"
#include "RTS_Survival/Missions/Warsaw/Enemy/WarsawEnemyRules.h"
#include "RTS_Survival/Missions/Warsaw/Rules/WarsawTypes.h"

class AWarsawDirector;
enum class ESkirmishOrderResult : uint8;

enum class EWarsawFighterPhase : uint8
{
	// Not asked for yet.
	Waiting,
	// Asked for, still loading.
	Arriving,
	Marching,
	// At its post, or attacking the headquarters.
	Holding,
	Gone
};

/** One unit of a group. */
struct FWarsawFighter
{
	FEnemyPlacementUnit Kind;
	TWeakObjectPtr<AActor> Unit;
	EWarsawFighterPhase Phase = EWarsawFighterPhase::Waiting;
	FVector Post = FVector::ZeroVector;
	// Set for a fixed post; a place in the ring has no facing.
	TOptional<float> PostYaw;
	// Orders back to the post and turns that did not help, since the last fight.
	int32 ReturnTries = 0;
	int32 TurnTries = 0;
	// What is left to drive; the last point is the post.
	TArray<FVector> Way;
	int32 NextPoint = 0;
	FWarsawProgress Progress;
	float UntilOrder = 0.f;
	bool bNeedsOrder = true;
	int32 SpawnTries = 0;
	// So a unit that is refused again and again writes one line.
	TOptional<ESkirmishOrderResult> LastRefusal;

	bool GetIsComing() const { return Phase == EWarsawFighterPhase::Waiting || Phase == EWarsawFighterPhase::Arriving; }
	bool GetIsOnMap() const { return Phase == EWarsawFighterPhase::Marching || Phase == EWarsawFighterPhase::Holding; }
};

enum class EWarsawGroupJob : uint8
{
	// Guards its place.
	Garrison,
	// Drives to the end of its path and digs in on the truck road of a pocket.
	Block,
	// Drives to the end of its path and goes after what it finds there.
	Island,
	// Drives over its path to the headquarters of the player and attacks it.
	Headquarters
};

/** Units of the Harvest with one job. */
struct FWarsawGroup
{
	int32 Id = 0;
	// Layout point of a garrison, else the path.
	FName Name;
	// Its row of fixed places in DA_Warschau_Forces; no such row = the ring.
	FName PostList;
	EWarsawGroupJob Job = EWarsawGroupJob::Garrison;
	EWarsawPocket Pocket = EWarsawPocket::None;
	// Ground points from the start to the place; empty for a garrison.
	TArray<FVector> Path;
	FVector Place = FVector::ZeroVector;
	float Yaw = 0.f;
	bool bIsDiggingIn = false;
	// Its units appear at their posts instead of at the start of the path.
	bool bIsThereAlready = false;
	bool bIsDeathTold = false;
	TArray<FWarsawFighter> Fighters;

	bool GetIsComing() const;
	bool GetIsGone() const;
	int32 CountOnMap() const;
	/** @return True when a living unit stands this close to the place. */
	bool GetIsAnyoneAtPlace(double Radius) const;
};

/** @brief Orders of the Harvest groups: marching over a path, digging in, returning after a chase. */
namespace WarsawGroups
{
	/** @brief Fills the group with units on its fixed posts, the rest round its place. */
	void Fill(const AWarsawDirector& Director, FWarsawGroup& Group, const TArray<FEnemyPlacementUnit>& Units, double Spread);

	/** @brief Gives a group that is on the map a new place and lets it march there. */
	void March(const AWarsawDirector& Director, FWarsawGroup& Group, const FVector& Place, double Spread);

	/** @return Where a unit of the group appears. */
	FVector GetSpawnPlace(const AWarsawDirector& Director, const FWarsawGroup& Group, int32 Fighter);
	float GetSpawnYaw(const FWarsawGroup& Group, int32 Fighter);

	/** @brief Takes over a unit that just appeared. */
	void Welcome(FWarsawGroup& Group, FWarsawFighter& Fighter, AActor& Unit);

	void Step(const AWarsawDirector& Director, FWarsawGroup& Group, float Seconds);
	/** @brief Takes every unit of the group off the map; units still loading are removed when they appear. */
	void Remove(FWarsawGroup& Group);
}
