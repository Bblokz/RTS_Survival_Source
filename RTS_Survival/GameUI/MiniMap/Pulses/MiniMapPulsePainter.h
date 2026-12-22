// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

class FSlateWindowElementList;
class UW_MiniMap;
struct FGeometry;

/** @brief Draws event pulses in the shared map overlay, inside the widget's round clip. */
class FMiniMapPulsePainter
{
public:
	/**
	 * @brief Keeps icons upright while following the map image through zoom and rotation.
	 * @param Map Supplies world time, map coordinates and image transform.
	 * @param Geometry Widget paint space.
	 * @param bIsTacticalMap Selects the larger marker size.
	 * @param Elements Slate output.
	 * @param LayerId Last occupied layer.
	 * @return Last layer used after drawing.
	 */
	static int32 Paint(const UW_MiniMap& Map,
	                   const FGeometry& Geometry, bool bIsTacticalMap, FSlateWindowElementList& Elements, int32 LayerId);
};
