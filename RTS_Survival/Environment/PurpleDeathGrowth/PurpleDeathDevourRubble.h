// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "PurpleDeathDevourWarmup.h"

class UMaterialInterface;
class UPurpleDeathGrowthSubsystem;
class UStaticMeshComponent;
class UWorld;

/**
 * @brief Rubble in the cover wears it too: the heaps of the map, the skirts under the houses and what falls off them.
 * One material for all of it reads the field of the growth, so nothing is decided here and host and guest see the same.
 * Only a picture.
 */
class FPurpleDeathDevourRubble
{
public:
	void Tick(const UPurpleDeathGrowthSubsystem& Growth);
	/**
	 * @brief Before the first nest opens: finds the pieces of the map and asks the renderer for their coat, a few in each call.
	 * @return Whether there is more to do.
	 */
	bool PrepareNext(const UWorld& World);
	/** @brief The cover is gone: the coat comes off, the pieces stay known. */
	void Sleep();
	void Reset();

	/** @return Whether a mesh with this path is rubble that the cover grows over. */
	static bool GetIsRubble(const FString& MeshPath);
	/** @return From how far away the coat of this mesh is drawn: the skirts under the houses have a distance of their own. */
	static float GetCoatDistanceCm(const FString& MeshPath);
	/** @return The same for a piece in the world. Instanced stones have no limit (0), however many places they lie at. */
	static float GetCoatDistanceCm(const UStaticMeshComponent& Piece);

private:
	TArray<TWeakObjectPtr<UStaticMeshComponent>> M_Pieces;
	TArray<TWeakObjectPtr<UStaticMeshComponent>> M_ToDress;
	FPurpleDeathCoatWarmup M_Warmup;
	TWeakObjectPtr<UMaterialInterface> M_Coat;
	TArray<TWeakObjectPtr<UStaticMeshComponent>> M_ToPrepare;
	int32 M_NextActor = 0;
	float M_NextLookTime = 0.f;
	bool bM_HasSearched = false;

	/** @brief A few actors of the map in each tick. */
	void SearchMap(const UWorld& World);
	void AddFallenRubble(const UWorld& World);
	void Add(UStaticMeshComponent& Piece);
	/** @brief A few pieces get the coat of now, or lose theirs when there is none; what is not ready comes back later. */
	void DressSome();
	static void Dress(UStaticMeshComponent& Piece, UMaterialInterface* Coat);
};
