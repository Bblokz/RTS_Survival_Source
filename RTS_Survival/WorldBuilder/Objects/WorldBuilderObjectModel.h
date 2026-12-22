// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"

#include "WorldBuilderObjectModel.generated.h"

class FPreviewScene;
class UMaterialInterface;
class UMeshComponent;
class UPrimitiveComponent;
class USkeletalMesh;
class UStaticMesh;
struct FWorldBuilderCatalogEntry;

/** One mesh of a placeable object; either the static or the skeletal mesh is set. */
USTRUCT()
struct FWorldBuilderModelPart
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<UStaticMesh> StaticMesh = nullptr;

	UPROPERTY()
	TObjectPtr<USkeletalMesh> SkeletalMesh = nullptr;

	UPROPERTY()
	TArray<TObjectPtr<UMaterialInterface>> Materials;

	TArray<float> CustomPrimitiveData;
	// Relative to the placed object.
	FTransform Transform;
};

/** What an object looks like, without its gameplay. */
USTRUCT()
struct FWorldBuilderObjectModel
{
	GENERATED_BODY()

	UPROPERTY()
	TArray<FWorldBuilderModelPart> Parts;

	// Around all parts, relative to the placed object.
	FBox Bounds = FBox(ForceInit);

	bool GetIsValid() const { return Parts.Num() > 0; }
	/** @return Distance from the object's pivot to the farthest side, seen from above, at scale 1. */
	float GetRadius() const;
};

/**
 * @brief Reads the look of placeable Blueprints. Each one is spawned once in a hidden world that never begins play, so
 * none of its gameplay runs in the builder; its meshes are kept and the actor is thrown away.
 */
UCLASS()
class UWorldBuilderModelLibrary : public UObject
{
	GENERATED_BODY()

public:
	UWorldBuilderModelLibrary();
	explicit UWorldBuilderModelLibrary(FVTableHelper& Helper);
	virtual ~UWorldBuilderModelLibrary() override;

	virtual void BeginDestroy() override;

	/** @return The model, or an invalid one (reported once) when the Blueprint has no meshes; loads on first use. */
	const FWorldBuilderObjectModel& GetModel(const FWorldBuilderCatalogEntry& Entry);

	/**
	 * Destroys the hidden world. Must happen before the level is left: a world that is still there when the engine cleans
	 * up between two levels is a leak, which stops the game.
	 */
	void CloseHiddenWorld();

	/** Creates the components that show one part; the caller owns them. */
	static UMeshComponent* CreatePartComponent(AActor& Owner, const FWorldBuilderModelPart& Part);

private:
	FWorldBuilderObjectModel ReadModel(const FWorldBuilderCatalogEntry& Entry);
	static void AddParts(const UPrimitiveComponent& Component, FWorldBuilderObjectModel& Model);

	UPROPERTY()
	TMap<FName, FWorldBuilderObjectModel> M_Models;

	TUniquePtr<FPreviewScene> M_HiddenWorld;
};
