// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "UObject/WeakObjectPtr.h"

class AActor;
class UInstancedStaticMeshComponent;
class UMaterialInterface;
class UStaticMesh;

/**
 * @brief Draws the skin and its roots once at the start of the match, out of sight. What is drawn for the first time is grey
 * until the driver has its shader ready: without this, slabs of default grey lie there for a second when the first canister bursts.
 * URuinLookWarmUp does the same for ruins, but starting that one also takes charge of all walls of the map.
 */
class FVelbertDeathWarmUp
{
public:
	/**
	 * @brief Puts one model into the scene, where nobody sees it but the renderer has to draw it.
	 * @param Holder Owns the piece; stands on the map.
	 * @param Model What will be drawn later.
	 * @param Skin What it will wear on every slot; null for its own.
	 */
	void Add(AActor& Holder, UStaticMesh* Model, UMaterialInterface* Skin);

	/** @brief Takes away what has been drawn. Call it until nothing is left. @return True when nothing is left. */
	bool Update();
	void Stop();

	/** @return Whether something is still being prepared, so that it would be grey now. */
	bool GetIsBusy() const { return not M_Pieces.IsEmpty(); }

private:
	struct FPiece
	{
		TWeakObjectPtr<UInstancedStaticMeshComponent> Component;
		double StartSeconds = 0.;
		// The last frame in which something of it was still missing.
		uint64 MissingFrame = 0;
	};

	TArray<FPiece> M_Pieces;

	static bool GetIsMissing(const UInstancedStaticMeshComponent& Component);
};
