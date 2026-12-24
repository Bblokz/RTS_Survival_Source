// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderLamp.h"

struct FWorldBuilderMirrorMap;
struct FWorldBuilderMirrorOptions;

/** Copies the placed lights of one side of a map onto the others. A light belongs to the side where it stands, wherever it shines. */
namespace WorldBuilderLampMirror
{
	/**
	 * @brief Works out the lights of the mirrored map.
	 * @param HalfMapCm Distance from the middle of the map to its edge.
	 * @param TakeKey Gives the key of a new light; one that already lies in the right place stays as it is.
	 */
	TArray<FWorldBuilderLamp> Copy(const FWorldBuilderMirrorOptions& Options, const TArray<FWorldBuilderLamp>& Lamps,
	                              double HalfMapCm, TFunctionRef<int32()> TakeKey);

	/** @return One light on another part of the map; the key is still that of the source. */
	FWorldBuilderLamp CopyLamp(const FWorldBuilderLamp& Source, const FWorldBuilderMirrorMap& Map, double HalfMapCm);
}
