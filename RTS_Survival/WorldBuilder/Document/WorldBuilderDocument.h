// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderTerrainData.h"
#include "WorldBuilderFog.h"
#include "WorldBuilderLamp.h"
#include "WorldBuilderLightFunction.h"
#include "WorldBuilderMission.h"
#include "WorldBuilderOwner.h"
#include "WorldBuilderRoad.h"

/** Limits and defaults of a custom map; files outside the limits are refused when they load. */
namespace WorldBuilderLimits
{
	inline constexpr int32 MaxNameLength = 40;
	inline constexpr int32 MaxDescriptionLength = 300;
	// Without decals and doodads, which have a limit of their own: FWorldBuilderObjectCounts.
	inline constexpr int32 MaxObjects = 16384;
	inline constexpr int32 MaxDoodads = 8096;
	// In a file they stand in one list.
	inline constexpr int32 MaxPlaced = MaxObjects + MaxDoodads;
	inline constexpr int32 MinStartPositions = 2;
	// The enemy of a mission has no start position of its own.
	inline constexpr int32 MinMissionStarts = 1;
	// Two players and the enemy base.
	inline constexpr int32 MinCoopStarts = 3;
	inline constexpr int32 MaxStartPositions = 4;
	// A headquarters needs this much room to the wall around the map.
	inline constexpr double StartEdgeMarginCm = 3000.0;
	// Landscape components per side; one component is 63 m. The template maps have the largest size.
	inline constexpr int32 SmallMapComponents = 8;
	inline constexpr int32 MediumMapComponents = 12;
	inline constexpr int32 LargeMapComponents = 16;
	inline constexpr int32 ComponentQuads = 63;
	inline constexpr float MinObjectScale = 0.25f;
	inline constexpr float MaxObjectScale = 4.f;
	// Of one side of an object, with its scale and its stretch together.
	inline constexpr float MinObjectSideScale = 0.1f;
	inline constexpr float MaxObjectSideScale = 10.f;
	inline constexpr float MaxObjectLiftCm = 2000.f;
}

/** A placed object. It has no height of its own: it stands on the ground, also after the ground is sculpted. */
struct FWorldBuilderObject
{
	// Unique on the map; objectives and undo name the object by it.
	int32 Key = INDEX_NONE;
	FName CatalogId;
	// World X and Y in cm; the map centre is the origin.
	FVector2D Position = FVector2D::ZeroVector;
	// Above the ground; negative sinks the object in.
	float LiftCm = 0.f;
	float Yaw = 0.f;
	float Scale = 1.f;
	// Tilt in degrees and size per side on top of Scale; only objects without an owner and of no fixed size have them.
	float Pitch = 0.f;
	float Roll = 0.f;
	FVector Stretch = FVector::OneVector;
	// Set for buildings and units, None for everything else.
	EWorldBuilderOwner Owner = EWorldBuilderOwner::None;
	// Aircraft that start in the air; the others start on the ground.
	bool bIsAirborne = false;

	/** @return Tilt and yaw together, without the slope of the ground. */
	FRotator GetRotation() const { return FRotator(Pitch, Yaw, Roll); }
	FVector GetFullScale() const { return Stretch * Scale; }
	/** @return How much larger the footprint can be than that of the model. */
	double GetFootScale() const { return Scale * FMath::Max(Stretch.X, Stretch.Y); }
	/** Brings the size of every side within the limits. */
	void LimitSize();

	bool operator==(const FWorldBuilderObject& Other) const = default;
};

struct FWorldBuilderStart
{
	FVector2D Position = FVector2D::ZeroVector;
	float Yaw = 0.f;

	bool operator==(const FWorldBuilderStart& Other) const = default;
};

/** Light of the map; without bIsCustom the landscape's own light stays. */
struct FWorldBuilderLighting
{
	bool bIsCustom = false;
	float SunYaw = 0.f;
	// Degrees above the horizon.
	float SunHeight = 45.f;
	// Multiplies the landscape's own values.
	float SunBrightness = 1.f;
	float FogDensity = 1.f;

	bool operator==(const FWorldBuilderLighting& Other) const = default;
};

/** What the sliders and the statements about the light offer. */
namespace WorldBuilderLightLimits
{
	inline constexpr float MinHeight = 8.f;
	inline constexpr float MaxHeight = 88.f;
	inline constexpr float MinBrightness = 0.1f;
	inline constexpr float MaxBrightness = 2.5f;
	inline constexpr float MaxFog = 6.f;
}

/** What the map lists show without loading a whole map. */
struct FWorldBuilderMapHeader
{
	FGuid Id;
	FString Name;
	FString Description;
	FName LandscapeId;
	int32 ComponentsPerSide = WorldBuilderLimits::MediumMapComponents;
	TArray<FWorldBuilderStart> Starts;
	FDateTime SavedAt = FDateTime(0);
	// Top-down picture, north up; empty until the first save.
	TArray<uint8> PreviewPng;
	// Set when saving: nothing keeps a match from starting, so the lobby may offer it.
	bool bIsPlayable = false;
	// Set when saving a skirmish map: every start has the crystals that two people on two PCs arrive for.
	bool bIsFitForLan = false;
	EWorldBuilderMapType Type = EWorldBuilderMapType::Skirmish;

	float GetHalfExtentCm() const;
	/** @return How many start positions the type of the map needs at least. */
	int32 GetMinStarts() const;
	bool GetHasEnoughStarts() const;
	/** @return The nearest place where a headquarters has room to the wall around the map. */
	FVector2D ClampStart(const FVector2D& Position) const;
};

/**
 * @brief A complete custom map in memory: the builder edits one, the map library saves and loads it and the play
 * subsystem applies it to the template level. Pure data, no objects of the running level.
 */
struct FWorldBuilderDocument
{
	/** @return An empty, flat map with a new id. */
	static TSharedRef<FWorldBuilderDocument> MakeNew(const FString& Name, FName LandscapeId, int32 ComponentsPerSide);

	/** @return The complete file content. */
	TArray<uint8> ToBytes() const;

	/**
	 * @brief Reads a map file. Players share these files, so every size and number is checked before use.
	 * @param Bytes Content of the file.
	 * @param OutError Why the file was refused, for the player.
	 * @return The map, or null when the file is damaged or from a newer game version.
	 */
	static TSharedPtr<FWorldBuilderDocument> FromBytes(const TArray<uint8>& Bytes, FText& OutError);
	/** @return Whether a later version of the game may have written the file, so that it is not worthless. */
	static bool GetMayBeOfNewerGame(const TArray<uint8>& Bytes);
	/** @return Whether the file says itself that it is a map of a newer version of the game. */
	static bool GetIsOfNewerGame(const TArray<uint8>& Bytes);
	/** @return Whether the whole file arrived; ReadHeader only looks at its head. */
	static bool GetIsWhole(const TArray<uint8>& Bytes);
	static bool ReadHeader(const TArray<uint8>& Bytes, FWorldBuilderMapHeader& OutHeader);

	/** @return A key that no object, group, point or road of this map has used. */
	int32 TakeKey();
	int32 AddObject(FWorldBuilderObject Object);
	int32 AddGroup(FWorldBuilderGroup Group);
	FWorldBuilderObject* FindObject(int32 Key);
	const FWorldBuilderObject* FindObject(int32 Key) const;
	bool RemoveObject(int32 Key);
	/** RemoveObject for many of them, in one go. */
	void RemoveObjects(const TSet<int32>& Keys);
	/** @param Latest By key: how each of these objects is from now on, or nothing for one that goes. */
	void ApplyObjects(TMap<int32, TOptional<FWorldBuilderObject>>&& Latest);
	/** @return Whether the enemy builds a base; on a co-op map it always does, at the start after those of the players. */
	bool GetHasEnemyBase() const;
	/** @return How many starts this map must have before it can be played. */
	int32 GetNeededStarts() const;
	/** @return Whether somebody can begin here. On a skirmish map any start can be taken; elsewhere those after the needed ones stay empty. */
	bool GetUsesStart(int32 Start) const;
	/** @return Whether the map has background sounds, or lights or fog that a trigger shows later. Older games know none of these. */
	bool GetHasAtmosphere() const;

	FWorldBuilderMapHeader Header;
	// Not initialised (no layers) until the landscape of the template level was bound for the first time.
	FWorldBuilderTerrainData Terrain;
	FWorldBuilderLighting Lighting;
	// The sounds in the background from the start of the match.
	EWorldBuilderAmbience Ambience = EWorldBuilderAmbience::None;
	FWorldBuilderMission Mission;
	// Sorted by key.
	TArray<FWorldBuilderObject> Objects;
	TArray<FWorldBuilderRoad> Roads;
	// Squares of local fog.
	TArray<FWorldBuilderFog> Fog;
	TArray<FWorldBuilderLamp> Lamps;
	FWorldBuilderLightFunction LightFunction;
	// Objects that were left out while loading, because this version of the game does not have them.
	int32 UnknownObjects = 0;
	// The file in the folder of maps that this map was opened from or last saved to; empty when that is not known.
	FString FilePath;

private:
	/** Takes out targets that are no longer on the map; their keys could go to a new object later. */
	void DropMissingTargets();
	/** Forces outside the walls, from a changed file, could never be reached; roads there would hang in the air. */
	void KeepContentOnMap();
	/** Counts the keys of a loaded map from 1 again, so they never reach the highest one a file may hold. */
	void RenumberKeys();

	int32 M_NextKey = 1;
};
