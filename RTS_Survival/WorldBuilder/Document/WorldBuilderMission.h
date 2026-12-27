// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishPersonality.h"
#include "RTS_Survival/Game/Difficulty/GameDifficulty.h"
#include "WorldBuilderEnemyFaction.h"
#include "WorldBuilderFilmClip.h"
#include "WorldBuilderOwnSound.h"
#include "WorldBuilderShot.h"
#include "WorldBuilderTrigger.h"
#include "WorldBuilderVariable.h"

/** Limits of the enemy forces and objectives on a map; larger lists in a file are refused. */
namespace WorldBuilderMissionLimits
{
	inline constexpr int32 MaxGroups = 40;
	inline constexpr int32 MaxRoutePoints = 12;
	inline constexpr int32 MaxUnitKinds = 8;
	inline constexpr int32 MaxUnitsPerGroup = 20;
	inline constexpr int32 MaxObjectives = 10;
	inline constexpr int32 MaxDescriptionLength = 240;
	inline constexpr int32 MaxTargets = 30;
	inline constexpr int32 MaxTitleLength = 60;
	inline constexpr int32 MaxPoints = 60;
	inline constexpr int32 MaxPointNameLength = 24;
	// Forces keep this far from the wall around the map.
	inline constexpr double EdgeMarginCm = 1000.0;
	inline constexpr int32 MaxRepeats = 20;
	inline constexpr float MaxMinutes = 60.f;
	inline constexpr float MinIntervalMinutes = 0.5f;
	// A patrol picks its next point at random, so it needs two to walk at all.
	inline constexpr int32 MinPatrolPoints = 2;
	// Stops closer together than this draw no line on the minimap.
	inline constexpr double MinWayCm = 100.0;
	inline constexpr float MaxQuietMinutes = 20.f;
	inline constexpr float MinEconomySpeed = 0.5f;
	inline constexpr float MaxEconomySpeed = 2.f;
	inline constexpr int32 MaxArmyLimit = 100;
	// Radius of a circle, and half the side of a box.
	inline constexpr double MinRegionCm = 300.0;
	inline constexpr double MaxRegionCm = 15000.0;
	inline constexpr double NewRegionCm = 2000.0;
	inline constexpr float MinObjectiveMinutes = 0.5f;
	inline constexpr int32 MaxStartResource = 5000;
	// A match without any Radixite cannot begin.
	inline constexpr int32 MinStartRadixite = 100;
}

/** What kind of game a map is for. */
enum class EWorldBuilderMapType : uint8
{
	Skirmish,
	Mission,
	Coop,
	// Keep last: the number of types.
	Count
};

enum class EWorldBuilderGroupType : uint8
{
	// Holds the place where it stands.
	Guard,
	// Walks between its route points, in random order.
	Patrol,
	// Attack-moves along its route.
	AttackWave,
	// Comes by air and joins the enemy AI.
	AirDrop,
	// Belongs to a player: stands on the map from the start, or arrives later and drives along its route.
	Own,
	// Keep last: the number of types.
	Count
};

/** The area around a point, for points that are regions. */
enum class EWorldBuilderRegionShape : uint8
{
	None,
	Circle,
	// Its sides run north and east.
	Box,
	// Keep last: the number of shapes.
	Count
};

/** What the player must do for an objective. */
enum class EWorldBuilderObjectiveKind : uint8
{
	Destroy,
	// Hold out until the time is over.
	Survive,
	// Bring a unit into a region.
	Reach,
	// Keep units in a region without enemies in it; the time only counts meanwhile.
	Hold,
	// Buildings and units of the player; losing one of the buildings or a whole force loses the match.
	Protect,
	// Its trigger starts it, completes it and lets it fail.
	ByTrigger,
	// Keep last: the number of kinds.
	Count
};

/** Kinds of units that a map can keep the players from training; a bit of FWorldBuilderPlayerRules::BlockedKinds each. */
enum class EWorldBuilderUnitKind : uint8
{
	Infantry,
	TeamWeapons,
	ArmoredCars,
	LightTanks,
	MediumTanks,
	HeavyTanks,
	Aircraft,
	// Keep last: the number of kinds, eight at most.
	Count
};

/** A number of units of one kind; the id is one of the catalog's units. */
struct FWorldBuilderUnits
{
	FName UnitId;
	int32 Count = 1;

	bool operator==(const FWorldBuilderUnits& Other) const = default;
};

/** A named place on the map, or a region around one. Enemy forces that use it move along when the player moves it. */
struct FWorldBuilderPoint
{
	// From the same row of numbers as the keys of the objects and groups.
	int32 Key = INDEX_NONE;
	FString Name;
	FVector2D Position = FVector2D::ZeroVector;
	EWorldBuilderRegionShape Shape = EWorldBuilderRegionShape::None;
	// To the north and to the east; a circle has its radius in both. Zero for a plain point.
	FVector2D HalfSize = FVector2D::ZeroVector;

	bool GetIsRegion() const { return Shape != EWorldBuilderRegionShape::None; }
	/** @return Whether the place lies in the region; never for a plain point. */
	bool GetContains(const FVector2D& Place) const;

	bool operator==(const FWorldBuilderPoint& Other) const;
};

/** One stop of a route. */
struct FWorldBuilderStop
{
	FVector2D Position = FVector2D::ZeroVector;
	// The point that decides the position, or none for a place of its own.
	int32 PointKey = INDEX_NONE;

	bool operator==(const FWorldBuilderStop& Other) const = default;
};

/** A force on the map: of the enemy, or units of a player. */
struct FWorldBuilderGroup
{
	// From the same row of numbers as the keys of the objects, so an objective can name either.
	int32 Key = INDEX_NONE;
	EWorldBuilderGroupType Type = EWorldBuilderGroupType::Guard;
	// Where the units appear, or land.
	FVector2D Position = FVector2D::ZeroVector;
	// The point that decides the position, or none for a place of its own.
	int32 PointKey = INDEX_NONE;
	float Yaw = 0.f;
	// Attack waves, patrols, forces of a player and what lands from the air: it patrols its stops afterwards.
	TArray<FWorldBuilderStop> Route;
	TArray<FWorldBuilderUnits> Units;
	// Forces with timing: minutes from the start of the match to the first one. A force of a player with 0 stands there already.
	float FirstMinutes = 2.f;
	// Forces with timing: how often it comes; 0 goes on for the whole match.
	int32 Repeats = 1;
	float IntervalMinutes = 3.f;
	// Attack waves: go on to the player's base after the last route point.
	bool bGoToPlayerBase = true;
	// Air drops: squads jump instead of landing with the transport.
	bool bParachute = false;
	// On easier matches the force stays away; those of a player always come.
	ERTSGameDifficulty MinDifficulty = ERTSGameDifficulty::NewToRTS;
	// Forces of a player on a co-op map: they belong to the second one.
	bool bForSecondPlayer = false;

	/** @return Whether it belongs to a player instead of the enemy. */
	bool GetIsOwn() const { return Type == EWorldBuilderGroupType::Own; }
	bool GetHasRoute() const { return Type != EWorldBuilderGroupType::Guard; }
	bool GetHasTiming() const { return Type != EWorldBuilderGroupType::Guard && Type != EWorldBuilderGroupType::Patrol; }
	/** @return Whether an objective or trigger can watch it: only forces that are on the map from the start. */
	bool GetCanBeTarget() const { return not GetHasTiming() || (GetIsOwn() && FirstMinutes <= 0.f); }
	/** @return Whether it can be a target of this kind of objective: players protect their own units and destroy the others. */
	bool GetFitsObjective(EWorldBuilderObjectiveKind Kind) const;
	bool GetComesAt(const ERTSGameDifficulty Difficulty) const { return GetIsOwn() || Difficulty >= MinDifficulty; }
	int32 GetUnitCount() const;
	/** @return Whether it has the stops that its type cannot do without; one that does not have them stays away. */
	bool GetHasGoal() const;
	/** @return Whether it goes from its place to somewhere else, along its stops or to a base. */
	bool GetHasWay() const;
	bool GetUsesPoint(int32 PlacedKey) const;
	/** Calls the visitor for where the units appear and for every stop of the route, with the point each is tied to. */
	void ForEachPlace(TFunctionRef<void(FVector2D& Position, int32& PointKey)> Visitor);

	bool operator==(const FWorldBuilderGroup& Other) const = default;
};

/** Something the player must do. */
struct FWorldBuilderObjective
{
	FString Title;
	EWorldBuilderObjectiveKind Kind = EWorldBuilderObjectiveKind::Destroy;
	// Destroy: keys of placed buildings and units of the enemy, and of enemy groups that stand on the map from the start.
	// Protect: the same of a player.
	TArray<int32> Targets;
	// Reach and Hold: the region.
	int32 PointKey = INDEX_NONE;
	// Survive, Hold and Protect; 0 protects until the other objectives are done.
	float Minutes = 0.f;
	// Below the title in the match. Empty: the game says there what to do.
	FString Description;
	// Not needed to win, and nothing is lost when it fails.
	bool bIsBonus = false;

	bool GetNeedsTargets() const;
	bool GetNeedsRegion() const;
	bool GetHasTime() const;
	/** @return Whether a clock runs for it in this map; protecting can also go on until the end of the match. */
	bool GetCountsTime() const { return GetHasTime() && GetCanBeDone(); }
	/** @return False for buildings to protect without a time: the other objectives decide when that ends. */
	bool GetCanBeDone() const { return Kind != EWorldBuilderObjectiveKind::Protect || Minutes > 0.f; }

	bool operator==(const FWorldBuilderObjective& Other) const;
};

/** Who the enemy is and how its base plays. On skirmish maps the lobby decides this instead. */
struct FWorldBuilderEnemyAI
{
	// Also decides which units the builder offers for the enemy.
	EWorldBuilderEnemyFaction Faction = EWorldBuilderEnemyFaction::Soviet;
	// Missions only; the enemy of a co-op map always has a base, at the last start position.
	bool bHasBase = false;
	ESkirmishPersonality Personality = ESkirmishPersonality::Balanced;
	ESkirmishBuildFocus BuildFocus = ESkirmishBuildFocus::Normal;
	// Soviets only: trains the units of the Director of Forge instead of the Director of Shield.
	bool bIsForge = false;
	// The base sends no attacks or scouts before this time.
	float QuietMinutes = 0.f;
	// Multiplies how fast it earns the points for buildings and units.
	float EconomySpeed = 1.f;
	// Most trained units alive at the same time; 0 for no limit.
	int32 ArmyLimit = 0;

	bool operator==(const FWorldBuilderEnemyAI& Other) const = default;
};

/** What the players start with and may train on a mission or co-op map. */
struct FWorldBuilderPlayerRules
{
	// Off: they start with what the game gives.
	bool bSetsResources = false;
	int32 Radixite = 600;
	int32 Metal = 200;
	int32 VehicleParts = 100;
	// A bit for each EWorldBuilderUnitKind that they cannot train.
	uint8 BlockedKinds = 0;

	bool GetIsBlocked(EWorldBuilderUnitKind Kind) const;
	void SetIsBlocked(EWorldBuilderUnitKind Kind, bool bIsBlocked);

	bool operator==(const FWorldBuilderPlayerRules& Other) const = default;
};

/** Rules of the whole match on a mission or co-op map. */
struct FWorldBuilderMatchRules
{
	// A side with WorldBuilderUnitLimit::MaxUnits gets no more units from the map.
	bool bHasUnitLimit = true;

	bool operator==(const FWorldBuilderMatchRules& Other) const = default;
};

/** The enemy forces, objectives and rules of a mission or co-op map; stays as it is on skirmish maps. */
struct FWorldBuilderMission
{
	TArray<FWorldBuilderPoint> Points;
	TArray<FWorldBuilderGroup> Groups;
	TArray<FWorldBuilderObjective> Objectives;
	FWorldBuilderEnemyAI EnemyAI;
	FWorldBuilderPlayerRules PlayerRules;
	TArray<FWorldBuilderTrigger> Triggers;
	// Folders in the list of triggers; the match does not use them.
	TArray<FWorldBuilderTriggerFolder> TriggerFolders;
	TArray<FWorldBuilderVariable> Variables;
	// What the camera shows before the match begins; missions only.
	TArray<FWorldBuilderShot> Shots;
	// The titles, sounds and effects of the same films.
	TArray<FWorldBuilderFilmClip> FilmClips;
	TArray<FWorldBuilderFilmMarker> FilmMarkers;
	// What the player imported for the films, used or not.
	TArray<FWorldBuilderOwnSound> OwnSounds;
	FWorldBuilderMatchRules MatchRules;

	FWorldBuilderGroup* FindGroup(int32 Key);
	const FWorldBuilderGroup* FindGroup(int32 Key) const;
	FWorldBuilderPoint* FindPoint(int32 Key);
	const FWorldBuilderPoint* FindPoint(int32 Key) const;
	/** @return The point with this key when it is a region, or null. */
	const FWorldBuilderPoint* FindRegion(int32 Key) const;
	/** @return Whether an objective asks to protect this building, so it belongs to the player. */
	bool GetIsProtected(int32 Key) const;
	/** @return Whether at least one objective that is not a bonus can be completed, by itself or by a trigger. */
	bool GetCanBeWon() const;
	/** @return Whether a trigger can win the match, also one that another trigger turns on first. */
	bool GetIsWonByTrigger() const;
	/** @return Whether a trigger that is on in the editor has such an action, and the match looks at it. */
	bool GetHasLiveAction(TFunctionRef<bool(const FWorldBuilderStatement&)> GetFits) const;
	/** @return Whether a force that is asked for stands in the region when the match begins. */
	bool GetHasForceIn(const FWorldBuilderPoint& Region, TFunctionRef<bool(const FWorldBuilderGroup&)> GetIsAsked) const;
	/** @return The smallest region that has the place, so that one inside another one can be clicked too; or null. */
	const FWorldBuilderPoint* FindRegionAt(const FVector2D& Place) const;
	/** Moves everything that is tied to a point to it, and unties what names a point that is gone. */
	void FollowPoints();
	/** Everything that names one point names another one instead. */
	void ReplacePoint(int32 OldKey, int32 NewKey);
	/** @return The wanted name, with a number behind it when a point has that name already. */
	FString MakePointName(const FString& Wanted) const;
	/** Takes groups or objects that are gone out of the objectives and triggers. For many keys this is as quick as for one. */
	void DropTargets(const TSet<int32>& Keys);
	void DropTarget(const int32 Key) { DropTargets({Key}); }
	/** What asks for one group or object asks for another one instead. */
	void ReplaceTarget(int32 OldKey, int32 NewKey);

	bool operator==(const FWorldBuilderMission& Other) const = default;
};
