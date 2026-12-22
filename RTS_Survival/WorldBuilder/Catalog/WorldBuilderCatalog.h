// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "RTS_Survival/Enemy/MissionPlacement/EnemyPlacementTypes.h"

#include "WorldBuilderCatalog.generated.h"

class UTexture2D;

/** The tabs of the object palette, in this order. */
UENUM(BlueprintType)
enum class EWorldBuilderCategory : uint8
{
	Resources,
	CapturePoints UMETA(DisplayName = "Capture points"),
	Garrisons,
	Buildings,
	Ruins,
	Industrial,
	Military,
	Farm,
	Walls UMETA(DisplayName = "Walls and fences"),
	Obstacles,
	Trees,
	Plants,
	Rocks,
	Props,
	Wrecks,
	// Soviet buildings that belong to the enemy; only offered on mission and co-op maps.
	EnemyBuildings UMETA(DisplayName = "Enemy buildings"),
	// Keep last: the number of categories.
	Count UMETA(Hidden)
};

/** One object that players can place on a custom map. */
USTRUCT(BlueprintType)
struct FWorldBuilderCatalogEntry
{
	GENERATED_BODY()

	// Written into saved maps: never change or reuse one, or old maps lose the object.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WorldBuilder")
	FName Id;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WorldBuilder")
	FText DisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WorldBuilder")
	EWorldBuilderCategory Category = EWorldBuilderCategory::Props;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WorldBuilder")
	TSoftClassPtr<AActor> ActorClass;

	// Picture in the palette, made by wb_icons.sh.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WorldBuilder")
	TSoftObjectPtr<UTexture2D> Icon;

	// Tilts with the ground under it; off for buildings and anything that must stand upright.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WorldBuilder")
	bool bAlignToSlope = false;

	// The scatter brush may place it: trees, plants, rocks and small props.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WorldBuilder")
	bool bCanScatter = false;

	// Off for objects whose gameplay depends on their real size, such as resources and garrisons.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WorldBuilder")
	bool bCanScale = true;

	// Only shown for templates of these landscapes; empty shows it everywhere.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WorldBuilder")
	TArray<FName> Landscapes;

	bool GetIsEnemyBuilding() const { return Category == EWorldBuilderCategory::EnemyBuildings; }
};

/** An enemy vehicle or squad that players can put into the groups of a mission. */
USTRUCT(BlueprintType)
struct FWorldBuilderUnitEntry
{
	GENERATED_BODY()

	// Written into saved maps: never change or reuse one.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WorldBuilder")
	FName Id;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WorldBuilder")
	FText DisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WorldBuilder")
	FEnemyPlacementUnit Unit;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WorldBuilder")
	TSoftObjectPtr<UTexture2D> Icon;
};

/** A landscape shader that a map can use: a template level with that shader, its layers and its light. */
USTRUCT(BlueprintType)
struct FWorldBuilderLandscapeTheme
{
	GENERATED_BODY()

	// Written into saved maps: never change or reuse one.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WorldBuilder")
	FName Id;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WorldBuilder")
	FText DisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WorldBuilder")
	FText Description;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WorldBuilder")
	TSoftObjectPtr<UWorld> TemplateMap;

	// Player-facing names of the paint layers, by landscape layer name.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WorldBuilder")
	TMap<FName, FText> LayerDisplayNames;

	// Pictures of the painted ground, by landscape layer name.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WorldBuilder")
	TMap<FName, TSoftObjectPtr<UTexture2D>> LayerIcons;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WorldBuilder")
	TSoftObjectPtr<UTexture2D> Icon;
};

/**
 * @brief Everything the world builder offers: landscapes and placeable objects. One asset, written by
 * Tools/WorldBuilder/wb_catalog_build.py; get it with UWorldBuilderCatalog::Get.
 */
UCLASS(BlueprintType)
class UWorldBuilderCatalog : public UDataAsset
{
	GENERATED_BODY()

public:
	/** @return The catalog asset, or null (with an error report) when it is missing. */
	static const UWorldBuilderCatalog* Get();

	const FWorldBuilderCatalogEntry* FindEntry(const FName Id) const;
	const FWorldBuilderLandscapeTheme* FindLandscape(const FName Id) const;
	const FWorldBuilderUnitEntry* FindUnit(const FName Id) const;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WorldBuilder")
	TArray<FWorldBuilderLandscapeTheme> Landscapes;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WorldBuilder")
	TArray<FWorldBuilderCatalogEntry> Entries;

	// Squads first; a new group starts with one of the first entry.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WorldBuilder")
	TArray<FWorldBuilderUnitEntry> Units;
};
