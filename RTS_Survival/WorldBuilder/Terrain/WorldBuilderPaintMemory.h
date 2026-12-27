// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "WorldBuilderTerrainData.h"

struct FWorldBuilderDocument;

namespace WorldBuilderPaint
{
	/**
	 * @brief Gives the ground the paint of a map that may have other layers. A layer that is not among these becomes the first one.
	 * @param Source The paint; as large as the target.
	 * @param Target Keeps its own layers, and gets new weights.
	 */
	void Convert(const FWorldBuilderTerrainData& Source, FWorldBuilderTerrainData& Target);
}

/**
 * Remembers the paint of the landscapes that a map had while it was open: another landscape has other layers, and somebody who
 * only wants to see it gets the paint back with the old landscape.
 */
class FWorldBuilderPaintMemory
{
public:
	/**
	 * @brief Call before the map gets another landscape, with the paint of now in the document.
	 * @param Document Its ground gets the old paint again when it had the landscape before, except where the player painted since.
	 * @param LandscapeId The one that it gets.
	 */
	void Change(const TSharedRef<FWorldBuilderDocument>& Document, FName LandscapeId);

private:
	struct FLeft
	{
		FName LandscapeId;
		FWorldBuilderTerrainData Ground;
		// The vertices that the player painted since then.
		TBitArray<> ArePainted;
	};

	/** Notes for every landscape that was left what the player painted since the last change. */
	void NotePainted(const FWorldBuilderTerrainData& Ground);
	/** Puts the paint of a landscape back at each place that nobody painted since it was left. */
	static void Restore(const FLeft& Left, FWorldBuilderTerrainData& Ground);

	TWeakPtr<FWorldBuilderDocument> M_Document;
	// The ground as the last change gave it to the map.
	FWorldBuilderTerrainData M_Given;
	TArray<FLeft> M_Left;
};
