// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "RTS_Survival/Buildings/FieldTrench/FieldTrenchLayout.h"
#include "RTS_Survival/Enemy/MissionPlacement/EnemyPlacementTypes.h"
#include "WorldBuilderDoodadLook.h"
#include "WorldBuilderObjectFacts.h"

#include "WorldBuilderCatalog.generated.h"

class UStaticMesh;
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
	// From here on everything has an owner; the Units tool shows these.
	EnemyBuildings UMETA(DisplayName = "Buildings"),
	Expansions UMETA(DisplayName = "Building expansions"),
	WeaponPits UMETA(DisplayName = "Weapon pits"),
	Barriers,
	Trenches,
	Tanks,
	Vehicles UMETA(DisplayName = "Armoured cars and trucks"),
	Infantry,
	TeamWeapons UMETA(DisplayName = "Team weapons"),
	Aircraft,
	// From here on nothing has gameplay; the Decals and doodads tool shows these.
	Doodads,
	DecalsCraters UMETA(DisplayName = "Decals: craters"),
	DecalsFire UMETA(DisplayName = "Decals: fire and soot"),
	DecalsRubble UMETA(DisplayName = "Decals: rubble and debris"),
	DecalsGround UMETA(DisplayName = "Decals: dirt, tracks and water"),
	DecalsFloors UMETA(DisplayName = "Decals: floors and cracks"),
	DecalsStains UMETA(DisplayName = "Decals: stains and wall damage"),
	DecalsMarkings UMETA(DisplayName = "Decals: signs and markings"),
	DecalsSpecial UMETA(DisplayName = "Decals: Radixite, frost and light"),
	// Keep last: the number of categories.
	Count UMETA(Hidden)
};

/** The tools that place catalog objects; each one shows its own categories. */
enum class EWorldBuilderPalette : uint8
{
	Objects,
	Units,
	Doodads
};

namespace WorldBuilderPalettes
{
	EWorldBuilderPalette Get(EWorldBuilderCategory Category);
}

/** Whose army something with an owner comes from. Only for the palette: a player can own things of either army. */
UENUM(BlueprintType)
enum class EWorldBuilderArmy : uint8
{
	None UMETA(DisplayName = "No army"),
	German,
	Soviet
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

	// Set instead of the class for meshes and decals that have no Blueprint.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WorldBuilder")
	FWorldBuilderDoodadLook Doodad;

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

	// Bits of EWorldBuilderObjectFact, for the badges on the picture. Only objects without an owner have them.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WorldBuilder")
	uint8 ObjectFacts = 0;

	// The fields from here on are only for things with an owner; UWorldBuilderOwnedUnits brings them into a match.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WorldBuilder|Units")
	EWorldBuilderArmy Army = EWorldBuilderArmy::None;

	// Shown in the builder instead of the actor: a German building is a truck until a match unfolds it.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WorldBuilder|Units")
	TSoftObjectPtr<UStaticMesh> ModelMesh;

	// For the few expansions that cannot be built without their headquarters: they come as they are.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WorldBuilder|Units")
	bool bSkipsConstruction = false;

	// The piece of trench that this is; None for everything else.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WorldBuilder|Units")
	EFieldTrenchPiece TrenchPiece = EFieldTrenchPiece::None;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WorldBuilder|Units")
	EFieldTrenchKit TrenchKit = EFieldTrenchKit::German;

	EWorldBuilderPalette GetPalette() const { return WorldBuilderPalettes::Get(Category); }
	EWorldBuilderObjectFact GetFacts() const { return static_cast<EWorldBuilderObjectFact>(ObjectFacts); }
	/** @return Whether it belongs to a player or the enemy. */
	bool GetHasOwner() const { return GetPalette() == EWorldBuilderPalette::Units; }
	/** @return Whether the player may tilt it and stretch its sides. */
	bool GetCanShape() const { return bCanScale && not GetHasOwner(); }
	bool GetIsAircraft() const { return Category == EWorldBuilderCategory::Aircraft; }
	/** @return Whether an objective or trigger can ask for it; a trench cannot be destroyed. */
	bool GetCanBeTarget() const { return GetHasOwner() && TrenchPiece == EFieldTrenchPiece::None; }
};

/** A vehicle or squad that players can put into the groups of a mission. */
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

	// German units, for the forces of the players; the others are for the enemy.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WorldBuilder")
	bool bIsForPlayer = false;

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
	/** @return The unit that a new force starts with, or null when the catalog has none for that side. */
	const FWorldBuilderUnitEntry* FindFirstUnit(bool bIsForPlayer) const;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WorldBuilder")
	TArray<FWorldBuilderLandscapeTheme> Landscapes;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WorldBuilder")
	TArray<FWorldBuilderCatalogEntry> Entries;

	// Squads first; a new group starts with one of the first entry of its side.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WorldBuilder")
	TArray<FWorldBuilderUnitEntry> Units;

private:
	// Where an entry was found before; it is checked at every use, because the list can be made again in the editor.
	mutable TMap<FName, int32> M_EntryIndices;
};
