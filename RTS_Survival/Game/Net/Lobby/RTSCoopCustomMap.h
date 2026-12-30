// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"

#include "RTSCoopCustomMap.generated.h"

struct FRTSStartWire;
class UTexture2D;

/**
 * @brief Names a player-made map, or a skirmish map of the game, in the lobby for two. Both PCs need the same file, so the
 * lobby compares its digest and never sends the map itself. The level comes from a fixed list: a package name from the other PC is not accepted.
 */
USTRUCT()
struct FRTSCoopCustomMap
{
	GENERATED_BODY()

	UPROPERTY()
	FGuid Id;

	/** Place of the level in the fixed list. */
	UPROPERTY()
	uint8 Level = 0;

	/** SHA-256 of the map file. */
	UPROPERTY()
	FString Digest;

	UPROPERTY()
	FString Name;

	/** How many players can start on the map. */
	UPROPERTY()
	uint8 StartCount = 0;

	/** A skirmish map: the lobby chooses teams and AI players. Otherwise both players fight the enemy of the map. */
	UPROPERTY()
	bool bIsSkirmish = false;

	bool Legal() const;
	bool operator==(const FRTSCoopCustomMap& Other) const;
	FString Package() const;
	/** @return Whether this PC has exactly this map file. */
	bool GetIsInstalled() const;
	/** @return Whether it is a map of the game itself, which needs no file. */
	bool GetIsShipped() const;
	void Put(FRTSStartWire& Wire) const;
	void Transfer(FArchive& Archive);

	/** @return INDEX_NONE for a level that custom maps cannot use. */
	static int32 FindLevel(const FString& Package);
};

/** @brief How the lobby reaches the player's maps; the world builder fills these in when the game starts. */
struct FRTSCoopCustomMapSource
{
	TFunction<TArray<FRTSCoopCustomMap>()> List;
	TFunction<bool(const FRTSCoopCustomMap&)> GetIsInstalled;
	/** Class paths that the match creates later; both PCs load them before it starts. */
	TFunction<TArray<FString>(const FRTSCoopCustomMap&)> ListClasses;

	/** Top-down picture of a map on this PC; null when the file has none. */
	TFunction<UTexture2D*(const FRTSCoopCustomMap&)> MakePicture;

	/** Where the start positions are on that picture: 0 to 1, from its upper left corner. */
	TFunction<TArray<FVector2D>(const FRTSCoopCustomMap&)> ListStarts;

	static FRTSCoopCustomMapSource& Get();
	/** @return The maps on this PC that two people can play: co-op maps and skirmish maps. */
	static TArray<FRTSCoopCustomMap> GetMaps();
};
