// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderDoodadLook.h"
#include "UObject/Object.h"

#include "WorldBuilderObjectModel.generated.h"

class FPreviewScene;
class UMaterialInterface;
class UPrimitiveComponent;
class USceneComponent;
class USkeletalMesh;
class UStaticMesh;
struct FWorldBuilderCatalogEntry;

/** One mesh or decal of a placeable object; only one of the two meshes or the decal is set. */
USTRUCT()
struct FWorldBuilderModelPart
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<UStaticMesh> StaticMesh = nullptr;

	UPROPERTY()
	TObjectPtr<USkeletalMesh> SkeletalMesh = nullptr;

	UPROPERTY()
	FWorldBuilderDoodadLook Decal;

	// Of a decal as well, which keeps it loaded.
	UPROPERTY()
	TArray<TObjectPtr<UMaterialInterface>> Materials;

	TArray<float> CustomPrimitiveData;
	// Whether decals show on it, as in a match.
	bool bReceivesDecals = true;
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
	static USceneComponent* CreatePartComponent(AActor& Owner, const FWorldBuilderModelPart& Part);

private:
	FWorldBuilderObjectModel ReadModel(const FWorldBuilderCatalogEntry& Entry);
	/** Adds the visible meshes of an actor of this class to the model. */
	void ReadActor(UClass& ActorClass, const FTransform& Transform, FWorldBuilderObjectModel& Model);
	/** @return The mesh of things that show another look than their class: trenches and German buildings. */
	static UStaticMesh* LoadOwnMesh(const FWorldBuilderCatalogEntry& Entry);
	static FWorldBuilderObjectModel ReadDoodad(const FWorldBuilderDoodadLook& Look);
	static void AddParts(const UPrimitiveComponent& Component, FWorldBuilderObjectModel& Model);

	UPROPERTY()
	TMap<FName, FWorldBuilderObjectModel> M_Models;

	// Aircraft: their class says how high they fly, and is asked for that every time one is moved.
	UPROPERTY()
	TArray<TObjectPtr<UClass>> M_KeptClasses;

	TUniquePtr<FPreviewScene> M_HiddenWorld;
};
