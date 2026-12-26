// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "WarsawStateful.generated.h"

UINTERFACE(BlueprintType, MinimalAPI)
class UWarsawStateful : public UInterface
{
	GENERATED_BODY()
};

/**
 * @brief Implemented by every Warschau actor that the mission switches (silos, gates, pockets, dump, junction).
 * The mission finds the actor by its tag; the states per tag are in Docs/Campaign/WarsawBuild.md, section 5.
 */
class RTS_SURVIVAL_API IWarsawStateful
{
	GENERATED_BODY()

public:
	/**
	 * @brief Lets the mission and its skip-forward set the same end look, so a checkpoint equals played progress.
	 * @param State The state number from the table in the build contract.
	 * @param bInstant True jumps to the end look without effects, animation or sound.
	 */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Warsaw")
	void SetWarsawState(int32 State, bool bInstant);

	/** @return The state that was set last, 0 before the first call. */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Warsaw")
	int32 GetWarsawState() const;
};
