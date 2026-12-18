// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

class AActor;
class UStaticMeshComponent;

/**
 * @brief How one static mesh component of a host actor differs from what its class gives it: another mesh (a
 * wall that picked one of its meshes, a crate that was handed its mesh), another place or size under the actor
 * (a wall that rises out of the ground, a parachute that opens), another material in its first slot (a wall
 * under construction). Names, meshes and materials are numbers of the ledger's path table.
 */
struct FRTSNetComponentLook
{
	// Runtime components use a one-based local slot instead of interning generated UObject names.
	uint32 NameNumber = 0;
	bool bByIndex = false;
	// Detached wreck parts and runtime meshes are positioned relative to the actor, regardless of parent.
	bool bActorSpace = false;
	FIntVector RotationShort = FIntVector::ZeroValue;
	// Zero: the mesh the class gives it.
	uint32 MeshNumber = 0;
	// Zero: no word about the material, unless bClearsMaterial.
	uint32 MaterialNumber = 0;
	// The first slot shows the mesh's own material again.
	bool bClearsMaterial = false;
	bool bHasRelativeLocation = false;
	// Whole centimetres, each within an int16.
	FIntVector RelativeLocationCm = FIntVector::ZeroValue;
	bool bHasRelativeScale = false;
	FIntVector RelativeScaleMilli = FIntVector(1000, 1000, 1000);

	bool operator==(const FRTSNetComponentLook& Other) const;
};

/**
 * @brief Component looks on the wire, as the extra of a runtime actor state: a count byte, then per look a
 * flags byte, the name number and, by flag, the mesh number, the material number, three int16 (low byte first)
 * and three uint16. Actor space adds pitch, yaw and roll as three compressed uint16. Numbers are written like a unit id (7 bits per byte). Pure.
 */
struct FRTSNetComponentLookWire
{
	static constexpr int32 MaxLooks = 8;
	static constexpr int32 LargestOffsetCm = 32767;
	static constexpr uint8 FlagHasMesh = 0x01;
	static constexpr uint8 FlagHasMaterial = 0x02;
	static constexpr uint8 FlagClearsMaterial = 0x04;
	static constexpr uint8 FlagHasRelativeLocation = 0x08;
	static constexpr uint8 FlagHasRelativeScale = 0x10;
	static constexpr uint8 FlagByIndex = 0x20;
	static constexpr uint8 FlagActorSpace = 0x40;
	static constexpr uint8 KnownFlags = 0x7F;

	/** @brief Writes at most MaxLooks; none gives no bytes at all. */
	static void Write(const TArray<FRTSNetComponentLook>& Looks, TArray<uint8>& OutBytes);
	/** @return False for unknown flags, more looks than MaxLooks, bytes left over or bytes that end early. */
	static bool TryRead(const uint8* Bytes, int32 NumBytes, TArray<FRTSNetComponentLook>& OutLooks);
};

/** What the host side needs to give a path a number, and the client side to turn a number into an asset. */
struct FRTSNetComponentLookPaths
{
	// Host: the number of a path (a component name goes through the same table).
	TFunction<uint32(const FString& Path)> GetNumber;
	// Client: the loaded object of a number, null while it is loading or when the number is unknown.
	TFunction<UObject*(uint32 Number)> FindLoaded;
	// Client: the text of a number, null when unknown.
	TFunction<const FString*(uint32 Number)> FindText;
};

/** Reads and shows component looks on actors. */
struct FRTSNetComponentLooks
{
	/**
	 * @brief Host: the looks of the actor's static mesh components that differ from their archetypes.
	 * @param bReadsFirstMaterial Whether the material in the first slot is part of the look (a wall under
	 * construction). Only a material that is an asset is told.
	 * @param OutPathNumbers Every number the looks name, for the feed to tell their texts first.
	 */
	static void ReadFrom(const AActor& Actor, bool bReadsFirstMaterial, const FRTSNetComponentLookPaths& Paths,
	                     TArray<FRTSNetComponentLook>& OutLooks, TArray<uint32>& OutPathNumbers);
	/**
	 * @brief Client: shows the looks on the copy.
	 * @return False while a mesh or material a look names is still loading: nothing of that look was applied,
	 * call again later. A component the copy does not have (the host made it during play) is made, for looks
	 * only, when the look names its mesh.
	 */
	static bool ApplyTo(AActor& Copy, const TArray<FRTSNetComponentLook>& Looks, const FRTSNetComponentLookPaths& Paths);
};
