// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "WorldBuilderMirror.h"

struct FWorldBuilderEdit;

/**
 * Mirroring while the player works. Copies only what one edit changed onto the other parts of the map: each changed thing
 * has its own twins there, and everything else stays as it is, also on a map that is not the same on all sides.
 */
namespace WorldBuilderAutoMirror
{
	/**
	 * @brief Copies the ground that an edit changed. Where an edit changed two places that belong together, the larger change
	 * wins, so a stroke across a seam counts on both sides.
	 * @param Terrain The ground after the edit.
	 */
	void CopyTerrain(const FWorldBuilderMirrorOptions& Options, const FWorldBuilderEdit& Edit, FWorldBuilderTerrainData& Terrain);

	/**
	 * @brief Copies the objects, roads, fog, starts, forces and points that an edit added, changed or removed.
	 * @param Document The map after the edit.
	 * @param OutCopy Receives the changes for undo.
	 * @return Why something was not copied, for the player; empty when all went well.
	 */
	FText CopyContent(const FWorldBuilderMirrorOptions& Options, WorldBuilderMirror::FGetMiddle GetMiddle,
	                  const FWorldBuilderEdit& Edit, FWorldBuilderDocument& Document, FWorldBuilderEdit& OutCopy);
}
