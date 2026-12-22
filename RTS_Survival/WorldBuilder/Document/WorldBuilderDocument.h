// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderTerrainData.h"
#include "WorldBuilderMission.h"

/** Limits and defaults of a custom map; files outside the limits are refused when they load. */
namespace WorldBuilderLimits
{
	inline constexpr int32 MaxNameLength = 40;
	inline constexpr int32 MaxDescriptionLength = 300;
	inline constexpr int32 MaxObjects = 6000;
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
	// Set when saving: the map passed the map check, so the lobby may offer it.
	bool bIsPlayable = false;
	// Set when saving a skirmish map: two people can play it on two PCs, from any of its starts.
	bool bIsFitForLan = false;
	EWorldBuilderMapType Type = EWorldBuilderMapType::Skirmish;

	float GetHalfExtentCm() const;
	/** @return How many start positions the type of the map needs at least. */
	int32 GetMinStarts() const;
	/** @return Whether there are enough starts and all of them stand clear of the wall around the map. */
	bool GetHasUsableStarts() const;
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
	static bool ReadHeader(const TArray<uint8>& Bytes, FWorldBuilderMapHeader& OutHeader);

	/** @return A key that no object, group or point of this map has used. */
	int32 TakeKey();
	int32 AddObject(FWorldBuilderObject Object);
	int32 AddGroup(FWorldBuilderGroup Group);
	FWorldBuilderObject* FindObject(int32 Key);
	const FWorldBuilderObject* FindObject(int32 Key) const;
	bool RemoveObject(int32 Key);
	/** @return Whether the enemy builds a base; on a co-op map it always does, at the start after those of the players. */
	bool GetHasEnemyBase() const;
	/** @return How many starts this map must have before it can be played. */
	int32 GetNeededStarts() const;

	FWorldBuilderMapHeader Header;
	// Not initialised (no layers) until the landscape of the template level was bound for the first time.
	FWorldBuilderTerrainData Terrain;
	FWorldBuilderLighting Lighting;
	FWorldBuilderMission Mission;
	// Sorted by key.
	TArray<FWorldBuilderObject> Objects;
	// Objects that were left out while loading, because this version of the game does not have them.
	int32 UnknownObjects = 0;

private:
	/** Takes out targets that are no longer on the map; their keys could go to a new object later. */
	void DropMissingTargets();
	/** Forces outside the walls, from a changed file, could never be reached. */
	void KeepForcesOnMap();
	/** Counts the keys of a loaded map from 1 again, so they never reach the highest one a file may hold. */
	void RenumberKeys();

	int32 M_NextKey = 1;
};
