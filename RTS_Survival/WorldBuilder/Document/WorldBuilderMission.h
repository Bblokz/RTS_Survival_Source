// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishPersonality.h"

/** Limits of the enemy forces and objectives on a map; larger lists in a file are refused. */
namespace WorldBuilderMissionLimits
{
	inline constexpr int32 MaxGroups = 40;
	inline constexpr int32 MaxRoutePoints = 12;
	inline constexpr int32 MaxUnitKinds = 8;
	inline constexpr int32 MaxUnitsPerGroup = 20;
	inline constexpr int32 MaxObjectives = 10;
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
	inline constexpr float MaxQuietMinutes = 20.f;
	inline constexpr float MinEconomySpeed = 0.5f;
	inline constexpr float MaxEconomySpeed = 2.f;
	inline constexpr int32 MaxArmyLimit = 100;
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
	// Keep last: the number of types.
	Count
};

/** A number of units of one kind; the id is one of the catalog's enemy units. */
struct FWorldBuilderUnits
{
	FName UnitId;
	int32 Count = 1;

	bool operator==(const FWorldBuilderUnits& Other) const = default;
};

/** A named place on the map. Enemy forces that use it move along when the player moves it. */
struct FWorldBuilderPoint
{
	// From the same row of numbers as the keys of the objects and groups.
	int32 Key = INDEX_NONE;
	FString Name;
	FVector2D Position = FVector2D::ZeroVector;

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

/** An enemy force on the map. */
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
	// Attack waves and patrols only.
	TArray<FWorldBuilderStop> Route;
	TArray<FWorldBuilderUnits> Units;
	// Attack waves and air drops: minutes from the start of the match to the first one.
	float FirstMinutes = 2.f;
	// Attack waves and air drops: how often it comes; 0 goes on for the whole match.
	int32 Repeats = 1;
	float IntervalMinutes = 3.f;
	// Attack waves: go on to the player's base after the last route point.
	bool bGoToPlayerBase = true;
	// Air drops: squads jump instead of landing with the transport.
	bool bParachute = false;

	bool GetHasRoute() const { return Type == EWorldBuilderGroupType::Patrol || Type == EWorldBuilderGroupType::AttackWave; }
	bool GetHasTiming() const { return Type == EWorldBuilderGroupType::AttackWave || Type == EWorldBuilderGroupType::AirDrop; }
	/** @return Whether an objective can ask to destroy it: only forces that are on the map from the start. */
	bool GetCanBeTarget() const { return not GetHasTiming(); }
	int32 GetUnitCount() const;
	bool GetUsesPoint(int32 PlacedKey) const;
	/** Calls the visitor for where the units appear and for every stop of the route, with the point each is tied to. */
	void ForEachPlace(TFunctionRef<void(FVector2D& Position, int32& PointKey)> Visitor);

	bool operator==(const FWorldBuilderGroup& Other) const = default;
};

/** Something the player must destroy. */
struct FWorldBuilderObjective
{
	FString Title;
	// Keys of enemy buildings and of groups that stand on the map from the start.
	TArray<int32> Targets;

	bool operator==(const FWorldBuilderObjective& Other) const;
};

/** How the enemy base plays. On skirmish maps the lobby decides this instead. */
struct FWorldBuilderEnemyAI
{
	// Missions only; the enemy of a co-op map always has a base, at the last start position.
	bool bHasBase = false;
	ESkirmishPersonality Personality = ESkirmishPersonality::Balanced;
	ESkirmishBuildFocus BuildFocus = ESkirmishBuildFocus::Normal;
	// Trains the units of the Director of Forge instead of the Director of Shield.
	bool bIsForge = false;
	// The base sends no attacks or scouts before this time.
	float QuietMinutes = 0.f;
	// Multiplies how fast it earns the points for buildings and units.
	float EconomySpeed = 1.f;
	// Most trained units alive at the same time; 0 for no limit.
	int32 ArmyLimit = 0;

	bool operator==(const FWorldBuilderEnemyAI& Other) const = default;
};

/** The enemy forces and objectives of a mission or co-op map; stays empty on skirmish maps. */
struct FWorldBuilderMission
{
	TArray<FWorldBuilderPoint> Points;
	TArray<FWorldBuilderGroup> Groups;
	TArray<FWorldBuilderObjective> Objectives;
	FWorldBuilderEnemyAI EnemyAI;

	FWorldBuilderGroup* FindGroup(int32 Key);
	const FWorldBuilderGroup* FindGroup(int32 Key) const;
	FWorldBuilderPoint* FindPoint(int32 Key);
	const FWorldBuilderPoint* FindPoint(int32 Key) const;
	/** Moves everything that is tied to a point to it, and unties what names a point that is gone. */
	void FollowPoints();
	/** @return The wanted name, with a number behind it when a point has that name already. */
	FString MakePointName(const FString& Wanted) const;
	/** Takes a group or object that is gone out of the objectives. */
	void DropTarget(int32 Key);

	bool operator==(const FWorldBuilderMission& Other) const = default;
};
