// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"

#include "WorldBuilderObjectStage.generated.h"

class USceneComponent;
class UWorldBuilderCatalog;
class UWorldBuilderGuideLines;
class UWorldBuilderModelLibrary;
class UWorldBuilderTerrain;
enum class EWorldBuilderPalette : uint8;

/** The meshes or the decal that show one placed object. */
USTRUCT()
struct FWorldBuilderObjectView
{
	GENERATED_BODY()

	UPROPERTY()
	TArray<TObjectPtr<USceneComponent>> Components;

	FName CatalogId;
	bool bIsDecal = false;
	// Bit of the part of the catalog that it is from.
	uint8 PaletteBit = 0;
	FTransform Transform;
};

/**
 * @brief Shows the placed objects and the coloured guide lines of the builder. Init it once, then SyncObject after every
 * change of an object in the document; guide lines are drawn anew each frame between ClearLines and FlushLines.
 */
UCLASS(NotBlueprintable, NotPlaceable, Transient)
class AWorldBuilderObjectStage : public AActor
{
	GENERATED_BODY()

public:
	AWorldBuilderObjectStage();

	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	void Init(const UWorldBuilderCatalog& Catalog, const UWorldBuilderTerrain& Terrain);

	void SyncAll(const FWorldBuilderDocument& Document);
	/** Creates, moves or (with a null object) removes what is shown for a key. */
	void SyncObject(int32 Key, const FWorldBuilderObject* Object);
	/** Puts the objects inside a world rectangle back on the ground after it was sculpted. */
	void SyncHeights(const FWorldBuilderDocument& Document, const FBox2D& WorldRect);

	/** Hides or shows all objects of one part of the catalog; hidden ones cannot be picked. The ghost always shows. */
	void SetIsPaletteShown(EWorldBuilderPalette Palette, bool bIsShown);
	/** @return How many placed objects are not hidden. */
	int32 GetShownCount() const;

	/** @return Key of the first object along the ray, or INDEX_NONE. Decals come after everything else, the top one first. */
	int32 PickObject(const FVector& RayStart, const FVector& RayDirection, double& OutDistance) const;
	/** @return Size of a catalog object around its pivot, at scale 1. */
	FBox GetObjectBounds(FName CatalogId) const;

	void ClearLines();
	void AddLine(const FVector& Start, const FVector& End, const FLinearColor& Color, float WidthCm);
	/** A ring that follows the ground. */
	void AddGroundRing(const FVector2D& Center, float RadiusCm, const FLinearColor& Color, float WidthCm);
	/** Straight lines from point to point on the ground. */
	void AddGroundPath(const TArray<FVector2D>& Points, const FLinearColor& Color, float WidthCm);
	/** The edge of a region on the ground. */
	void AddRegion(const FWorldBuilderPoint& Region, const FLinearColor& Color, float WidthCm);
	/** The footprint of an object on the ground. */
	void AddObjectFrame(int32 Key, const FLinearColor& Color, float WidthCm);
	/** Shows the lines added since ClearLines; far lines are drawn wider, so they stay visible. */
	void FlushLines();
	UPrimitiveComponent* GetLines() const;

	// Key of the object that follows the cursor before it is placed.
	static constexpr int32 GhostKey = -2;

private:
	bool GetIsValidCatalog() const;
	bool GetIsValidTerrain() const;
	bool GetIsValidModels() const;
	void RemoveView(int32 Key);
	void CreateView(FWorldBuilderObjectView& View, FName CatalogId, int32 Key);
	bool GetIsHidden(int32 Key, const FWorldBuilderObjectView& View) const;
	void ShowOrHide(int32 Key, const FWorldBuilderObjectView& View) const;

	UPROPERTY()
	TObjectPtr<const UWorldBuilderCatalog> M_Catalog = nullptr;

	UPROPERTY()
	TObjectPtr<const UWorldBuilderTerrain> M_Terrain = nullptr;

	UPROPERTY()
	TObjectPtr<UWorldBuilderModelLibrary> M_Models = nullptr;

	UPROPERTY()
	TMap<int32, FWorldBuilderObjectView> M_Views;

	uint8 M_HiddenPalettes = 0;

	UPROPERTY()
	TObjectPtr<UWorldBuilderGuideLines> M_Lines = nullptr;
};
