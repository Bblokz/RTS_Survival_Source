// Copyright (C) 2020-2025 Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "RTSStagedPathTestLibrary.generated.h"

class ANavigationData;

/**
 * @brief Editor-script check of FRTSNavigationHelpers::ContinueSearchLimitedPath on a real navmesh: finds one
 * path the way unit moves do and reports it before and after the search-limited part is continued.
 */
UCLASS()
class RTS_SURVIVAL_API URTSStagedPathTestLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/**
	 * @param WorldContextObject World whose navigation system runs the searches.
	 * @param NavigationData Navmesh of the agent to test.
	 * @param Start Path start.
	 * @param End Path goal.
	 * @return One line: the single-search result, then the continued path, with lengths in metres.
	 */
	UFUNCTION(BlueprintCallable, Category = "RTS|Navigation|Tests", meta = (WorldContext = "WorldContextObject"))
	static FString DescribeStagedPath(const UObject* WorldContextObject, ANavigationData* NavigationData,
	                                  FVector Start, FVector End);
};
