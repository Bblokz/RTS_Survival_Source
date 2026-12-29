// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "UObject/WeakObjectPtr.h"
#include "UObject/WeakObjectPtrTemplates.h"

class AActor;
class ADestructableEnvActor;
class UBoxComponent;
class UInstancedStaticMeshComponent;
class UPrimitiveComponent;
class UStaticMesh;
class UWorld;

/**
 * @brief Keeps the Soviet base off the ruined houses, on the host. The site check of the enemy base asks for every kind of
 * object except destructible ones, and the houses are destructible, so an air drop field stood on one and its paratroopers
 * landed where nobody can walk. Invisible boxes with the object type of building sites lie on all closed ground of
 * destructibles, and on the smaller solid pieces too: stores, street furniture and trees. Only the planning of enemy bases asks for that type; every other query ignores the boxes.
 */
class FCoopParisClosedGround
{
public:
	/** @brief Call before the Soviets plan their base. Does nothing the second time. */
	void Start(UWorld& World);

	/**
	 * @brief Gives the ground back where a house has fallen; where its rubble still closes the ground the box stays.
	 * A ruin that falls in sections swaps its blocks for one per section with the first fall. Its ground is free only when
	 * no section closes any of it and units can walk there.
	 */
	void Step();

	/** @return How many boxes lie on the map. */
	int32 GetCount() const { return M_Blocks.Num(); }

	/** @return A new invisible box on the holder that only the planning of enemy bases sees. */
	static UBoxComponent* AddBox(AActor& Holder, const FTransform& Place, const FVector& Extent);

private:
	struct FBlock
	{
		// The part of a house that closes the navmesh, or the mesh of a smaller piece.
		TWeakObjectPtr<const UPrimitiveComponent> Source;
		TWeakObjectPtr<UBoxComponent> Box;
		// Only for the navigation blocks of a house.
		TWeakObjectPtr<const ADestructableEnvActor> House;
	};

	void CoverDestructible(AActor& Holder, const ADestructableEnvActor& Actor);
	static bool GetClosesGround(const UPrimitiveComponent& Source);
	/** @return Whether a section of the house still stands on this ground, or no unit can walk there yet. */
	static bool GetIsStillClosed(const FBlock& Block);
	static UBoxComponent* CoverMesh(AActor& Holder, const UStaticMesh& Mesh, const FTransform& Place);
	static UBoxComponent* CoverSource(AActor& Holder, const UBoxComponent& Source);
	/**
	 * @brief Closes the back walls and heaps, which are instances in plain actors: solid, never destroyed, but of the object type
	 * that the site check does not ask for.
	 * @return How many.
	 */
	static int32 CoverWalls(UWorld& World, AActor& Holder);
	static int32 CoverGroup(AActor& Holder, const UInstancedStaticMeshComponent& Group);
	/** @brief The site check does not know where the playable ground ends. */
	static void CloseEdges(AActor& Holder);

	TWeakObjectPtr<AActor> M_Holder;
	TArray<FBlock> M_Blocks;
};
