// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "Engine/World.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "Subsystems/WorldSubsystem.h"
#include "WorldBuilderMapLook.h"

#include "WorldBuilderPlaySubsystem.generated.h"

class AWorldBuilderFogSheets;
class AWorldBuilderLampLights;
class AWorldBuilderRoadMeshes;
class UWorldBuilderTerrain;

/**
 * @brief Turns the template level into the custom map when a skirmish on one starts: ground, paint, light and objects,
 * all before any actor begins play, so the game finds a normal level. Does nothing on other maps and in the builder.
 */
UCLASS()
class UWorldBuilderPlaySubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;

	const UWorldBuilderTerrain* GetTerrain() const { return M_LevelGround ? M_LevelGround : M_Terrain; }
	/** @return The roads of the match; null on a map without roads. */
	const AWorldBuilderRoadMeshes* GetRoadMeshes() const { return M_RoadMeshes; }
	/** @return The local fog of the match; null on a map without fog. */
	const AWorldBuilderFogSheets* GetFogSheets() const { return M_FogSheets; }
	const AWorldBuilderLampLights* GetLampLights() const { return M_LampLights; }
	/** @return The light, lamps, fog and background sounds as they are now. */
	FWorldBuilderMapLook& GetMapLook() { return M_MapLook; }
	/** @return The actors of the map's objects, in the order of the map file; empty where one could not be made and for
	 * everything with an owner, which UWorldBuilderOwnedUnits makes. */
	const TArray<TWeakObjectPtr<AActor>>& GetObjectActors() const { return M_ObjectActors; }

private:
	void OnActorsInitialized(const UWorld::FActorsInitializedParams& Params);
	/** @return Id of the custom map that the running match is on, or an invalid one. */
	FGuid GetMatchMapId() const;
	/** @return Whether the running match is a co-op match on a custom map. */
	bool GetIsCoopMatch() const;
	TSharedPtr<FWorldBuilderDocument> LoadCoopDocument(FText& OutError) const;
	/** Two people play a skirmish map of the game: the level is complete, only the enemy placed in it has to go. */
	void JoinShippedLevel(const TSharedRef<FWorldBuilderDocument>& Document);
	/** Puts the map into the level. */
	void ApplyDocument(const TSharedRef<FWorldBuilderDocument>& Document);
	/** @return The map of this match, or null with the reason when its file no longer fits what the lobby showed. */
	TSharedPtr<FWorldBuilderDocument> LoadMatchDocument(const FGuid& MapId, FText& OutError) const;
	/** Stops the skirmish from starting on the bare template; the main menu opens once the level runs. */
	void Fail(const FString& Reason);
	/** The template brings an enemy of its own, which would take the place of the enemy of this match. */
	void RemoveTemplateEnemy() const;
	bool ApplyTerrain(const FWorldBuilderDocument& Document);
	void SpawnObjects(const FWorldBuilderDocument& Document);
	/** Both players of a two-player match do this for themselves; roads are only a look. */
	void ShowRoads(const FWorldBuilderDocument& Document);
	/** Like the roads: both players make their own. M_MapLook says which of it can be seen. */
	void MakeFog(const FWorldBuilderDocument& Document);
	void MakeLamps(const FWorldBuilderDocument& Document);
	/** The co-op network code knows level actors by name, so both PCs give an object the same name and mark it as one. */
	AActor* SpawnCoopObject(UClass& ActorClass, const FTransform& Transform, int32 Key) const;
	/** Moves the walls around the map and the fog of war to the size of a smaller map. */
	void FitLevelToSize(float HalfExtentCm) const;
	/** @return False when the level has no navmesh at all. */
	bool FinishNavigation() const;

	UPROPERTY()
	TObjectPtr<UWorldBuilderTerrain> M_Terrain = nullptr;

	// Instead of M_Terrain on a map of the game, whose ground and navmesh stay as they are.
	UPROPERTY()
	TObjectPtr<UWorldBuilderTerrain> M_LevelGround = nullptr;

	UPROPERTY()
	TObjectPtr<AWorldBuilderRoadMeshes> M_RoadMeshes = nullptr;

	UPROPERTY()
	TObjectPtr<AWorldBuilderFogSheets> M_FogSheets = nullptr;

	UPROPERTY()
	TObjectPtr<AWorldBuilderLampLights> M_LampLights = nullptr;

	FDelegateHandle M_ActorsInitializedHandle;
	FWorldBuilderMapLook M_MapLook;
	TArray<TWeakObjectPtr<AActor>> M_ObjectActors;
	bool bM_HasFailed = false;
};
