// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WorldFreezeRelay.generated.h"

class USphereComponent;
class UStaticMesh;
class UStaticMeshComponent;

/**
 * @brief One Cold Mortar relay of the freeze chain as it stands on the campaign map. UWorldFreezeChainManager spawns
 * one per built slot and replaces them all on every redraw, so nothing may keep this actor: keep the slot.
 * The mesh has no collision; a sphere takes the player's click.
 */
UCLASS(NotBlueprintable)
class RTS_SURVIVAL_API AWorldFreezeRelay : public AActor
{
	GENERATED_BODY()

public:
	AWorldFreezeRelay();

	/**
	 * @brief Dresses the relay for its slot.
	 * @param RelaySlot Slot on the chain route, counted from the freeze engine.
	 * @param RelayMesh The standing relay or its wreck.
	 * @param MeshScale Scale of the mesh; the click sphere keeps its own size.
	 * @param ClickRadius Radius of the sphere the player clicks, in world units.
	 */
	void SetupRelay(int32 RelaySlot, UStaticMesh* RelayMesh, float MeshScale, float ClickRadius);

	int32 GetRelaySlot() const { return M_RelaySlot; }

	UStaticMeshComponent* GetRelayMeshComponent() const { return M_RelayMesh; }

private:
	UPROPERTY(VisibleAnywhere, Category = "World Campaign|Freeze Chain")
	TObjectPtr<UStaticMeshComponent> M_RelayMesh;

	// Blocks only the visibility channel, which the map's click trace uses.
	UPROPERTY(VisibleAnywhere, Category = "World Campaign|Freeze Chain")
	TObjectPtr<USphereComponent> M_ClickSphere;

	UPROPERTY(VisibleAnywhere, Category = "World Campaign|Freeze Chain")
	int32 M_RelaySlot = INDEX_NONE;
};
