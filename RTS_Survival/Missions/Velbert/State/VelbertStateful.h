// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "VelbertStateful.generated.h"

UINTERFACE(BlueprintType, MinimalAPI)
class UVelbertStateful : public UInterface
{
	GENERATED_BODY()
};

/**
 * @brief Implemented by every Velbert actor that the mission switches (mills, lies, dummies, trains, gun places, bridge).
 * The mission finds the actor by its tag; the states per tag are in Docs/Campaign/VelbertBuild.md, section 7.
 */
class RTS_SURVIVAL_API IVelbertStateful
{
	GENERATED_BODY()

public:
	/**
	 * @brief Lets the mission and its skip-forward set the same end look, so a checkpoint equals played progress.
	 * @param State The state number from the table in the build contract.
	 * @param bInstant True jumps to the end look without effects, animation or sound.
	 */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Velbert")
	void SetVelbertState(int32 State, bool bInstant);

	/** @return The state that was set last, 0 before the first call. */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Velbert")
	int32 GetVelbertState() const;
};
