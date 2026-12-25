// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"

/** Where copies of selected things go, so that they stay on the map and keep their distances. */
namespace WorldBuilderCopyPlace
{
	/**
	 * @param Covered The places of all things that are copied.
	 * @param HalfCm FWorldBuilderHeader::GetHalfExtentCm.
	 * @return The nearest offset with which all of them stay on the map, as far as they fit on it.
	 */
	FVector2D KeepOnMap(const FBox2D& Covered, const FVector2D& Offset, double HalfCm);
	/** @return How far beside the originals the copies go: north-east of them, or the other way where the map ends. */
	FVector2D FindBeside(const FBox2D& Covered, double OffsetCm, double HalfCm);
}
