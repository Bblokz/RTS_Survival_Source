// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "UObject/WeakObjectPtr.h"
#include "UObject/WeakObjectPtrTemplates.h"

class AActor;
class UBoxComponent;
class UWorld;

/**
 * @brief Keeps the Soviet base off the ruined houses, on the host. The site check of the enemy base asks for every kind of
 * object except destructible ones, and the houses are destructible, so an air drop field stood on one and its paratroopers
 * landed where nobody can walk. Invisible boxes with the object type of building sites lie on all closed ground of
 * destructibles. Only the planning of enemy bases asks for that type; every other query ignores the boxes.
 */
class FCoopParisClosedGround
{
public:
	/** @brief Call before the Soviets plan their base. Does nothing the second time. */
	void Start(UWorld& World);

	/** @brief Gives the ground back where a house has fallen; where its rubble still closes the ground the box stays. */
	void Step();

	/** @return How many boxes lie on the map. */
	int32 GetCount() const { return M_Blocks.Num(); }

	/** @return A new invisible box on the holder that only the planning of enemy bases sees. */
	static UBoxComponent* AddBox(AActor& Holder, const FTransform& Place, const FVector& Extent);

private:
	struct FBlock
	{
		// The part of the house that closes the navmesh.
		TWeakObjectPtr<const UBoxComponent> Source;
		TWeakObjectPtr<UBoxComponent> Box;
	};

	static bool GetClosesGround(const UBoxComponent& Box);
	static UBoxComponent* CoverSource(AActor& Holder, const UBoxComponent& Source);

	TWeakObjectPtr<AActor> M_Holder;
	TArray<FBlock> M_Blocks;
};
