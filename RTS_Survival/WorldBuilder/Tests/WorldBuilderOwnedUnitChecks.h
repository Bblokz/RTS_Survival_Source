// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "CoreMinimal.h"

class UWorldBuilderEditor;
struct FWorldBuilderDocument;

/** What the automatic tests of the builder and the match check about placed units; both calls return what is wrong. */
namespace WorldBuilderOwnedUnitChecks
{
	/**
	 * @brief Builder: places one thing of each category and army for each owner of the map, aircraft also in the air.
	 * @param Corner Place of the first one; the others stand up to 60 m to the north and 420 m to the east of it.
	 * @param Place Clicks an object onto the map, as the test does it everywhere else.
	 * @return Empty when each has the right owner and something to show.
	 */
	FString PlaceSamples(UWorldBuilderEditor& Editor, const FVector2D& Corner,
	                     TFunctionRef<void(FName, const FVector2D&)> Place);

	/**
	 * @brief Match: looks for every placed building and unit of the map. Call when the match runs for some seconds.
	 * @param bMayBeFought Whether some of them can have died by now; then a missing one is no problem.
	 * @return Empty when all came, belong to the right player and are finished.
	 */
	FString CheckMatch(UWorld& World, const FWorldBuilderDocument& Document, bool bMayBeFought);
}

#endif
