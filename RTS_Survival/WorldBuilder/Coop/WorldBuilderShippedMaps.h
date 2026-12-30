// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"

class USkirmishMapDefinition;
struct FRTSCoopCustomMap;
struct FWorldBuilderDocument;

/**
 * @brief The skirmish maps of the game itself, as the two-player lobby and match know a custom map. The level is complete, so
 * its document only holds a header with the starts.
 */
namespace WorldBuilderShippedMaps
{
	/** @return The same id on every PC. */
	RTS_SURVIVAL_API FGuid GetId(const USkirmishMapDefinition& Map);

	/** @return False for a level that is not in the fixed list of FRTSCoopCustomMap, or without two to four starts. */
	RTS_SURVIVAL_API bool TryDescribe(const USkirmishMapDefinition& Map, FRTSCoopCustomMap& OutMap);

	/** Adds every map of the game that two people can play. */
	void Append(TArray<FRTSCoopCustomMap>& Maps);

	/** @return Null when this PC does not have exactly this map. */
	USkirmishMapDefinition* Find(const FRTSCoopCustomMap& Map);
	USkirmishMapDefinition* FindById(const FGuid& Id);

	RTS_SURVIVAL_API TSharedRef<FWorldBuilderDocument> MakeDocument(const USkirmishMapDefinition& Map);
}
