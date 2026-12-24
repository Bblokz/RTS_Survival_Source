// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "Engine/TimerHandle.h"
#include "Subsystems/WorldSubsystem.h"

#include "WorldBuilderOwnedUnits.generated.h"

class ASquadController;
class UWorldBuilderTerrain;
struct FStreamableHandle;
struct FWorldBuilderCatalogEntry;
struct FWorldBuilderDocument;
struct FWorldBuilderObject;

/**
 * @brief Brings the buildings and units that the author of a map placed for somebody into the match, on every kind of map.
 * UWorldBuilderPlaySubsystem gives it the map; it waits until the players are known and the game can make units.
 */
UCLASS()
class UWorldBuilderOwnedUnits : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;

	/** Call before any actor begins play. On the PC of a guest nothing follows: the host makes everything. */
	void Init(const TSharedRef<FWorldBuilderDocument>& Document, UWorldBuilderTerrain& Terrain);

	/** @return Whether everything that comes is there; also when the map has nothing of this kind. */
	bool GetHasFinished() const { return bM_HasFinished; }
	/** @return What is left in the level of a placed object. */
	TArray<AActor*> GetActors(int32 Key) const;
	/** @return One when the object came into the match, dead or alive by now. */
	int32 CountArrived(const int32 Key) const { return M_Actors.Contains(Key) ? 1 : 0; }
	/** @return Player number that an object was made for; INDEX_NONE when it did not come. */
	int32 GetPlayerOf(int32 Key) const;

private:
	/** Waits for the players and the unit spawner, then loads what the map needs. */
	void TryStart();
	/** @return Whether every start position has its player, and in co-op both people are there. */
	bool GetArePlayersKnown() const;
	/** Chooses the objects that come and whose they are. */
	void ListObjects();
	void HandleClassesLoaded();
	/** Makes as many as fit into a part of a frame, then goes on in the next one. */
	void SpawnNext();
	AActor* SpawnObject(const FWorldBuilderObject& Object, const FWorldBuilderCatalogEntry& Entry, int32 Player) const;
	AActor* SpawnTrench(const FTransform& Transform, const FWorldBuilderCatalogEntry& Entry, int32 Player) const;
	/** Soldiers that crew a gun get another controller; they are still the same placed squad. */
	void HandleSquadReplaced(const ASquadController& OldSquad, ASquadController& NewSquad);

	struct FComing
	{
		// Index in the objects of the map.
		int32 Object = INDEX_NONE;
		int32 Player = INDEX_NONE;
	};

	TSharedPtr<FWorldBuilderDocument> M_Document;

	UPROPERTY()
	TObjectPtr<UWorldBuilderTerrain> M_Terrain = nullptr;

	TArray<FComing> M_Coming;
	int32 M_NextComing = 0;
	// By key of the object. What died stays in the list, as a pointer that is no longer valid.
	TMap<int32, TWeakObjectPtr<AActor>> M_Actors;
	TMap<int32, int32> M_Players;
	// Keeps the classes in memory until everything is there.
	TSharedPtr<FStreamableHandle> M_Classes;
	FDelegateHandle M_ReplacedHandle;
	FTimerHandle M_StartTimerHandle;
	bool bM_HasFinished = true;
};
