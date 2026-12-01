// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * @brief How much the campaign map was enlarged on 2026-11-27, when places stood too close for the size of their
 * pieces. The level, the pinned places and build spots in DefaultGame.ini, the generator spacing and the division
 * Blueprints were scaled by Source/Tools/WorldMapPieces/scale_world.py; the code defaults that are a distance between
 * places are multiplied by this factor. Sizes measured against a piece or a road are not scaled.
 */
namespace WorldCampaignMapScale
{
	// 1.6 on 2026-11-27, times 1.33 on 2026-12-01.
	constexpr float DistanceScale = 1.6f * 1.33f;
}
