// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderFog.h"

struct FWorldBuilderMirrorMap;
struct FWorldBuilderMirrorOptions;

/** Copies the local fog of one side of a map onto the others. A square belongs to the side where its middle lies. */
namespace WorldBuilderFogMirror
{
	/**
	 * @brief Works out the squares of the mirrored map. The wind keeps its direction: it blows one way over the whole map.
	 * @param HalfMapCm Distance from the middle of the map to its edge.
	 * @param TakeKey Gives the key of a new square; one that already lies in the right place stays as it is.
	 */
	TArray<FWorldBuilderFog> Copy(const FWorldBuilderMirrorOptions& Options, const TArray<FWorldBuilderFog>& Squares,
	                              double HalfMapCm, TFunctionRef<int32()> TakeKey);

	/** @return One square on another part of the map; the key is still that of the source. */
	FWorldBuilderFog CopySquare(const FWorldBuilderFog& Source, const FWorldBuilderMirrorMap& Map, double HalfMapCm);
}
