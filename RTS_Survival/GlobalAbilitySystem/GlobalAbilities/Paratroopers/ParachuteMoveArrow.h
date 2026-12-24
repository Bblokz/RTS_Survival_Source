// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "ParachuteMoveArrow.generated.h"

class ULineBatchComponent;

/**
 * @brief The dashed arrow from a soldier under his parachute to the spot he will walk to once he is down.
 * Owned by his descent component: Show every tick while he has an order, Hide when he has none, Destroy on landing.
 */
USTRUCT()
struct FParachuteMoveArrow
{
	GENERATED_BODY()

	/**
	 * @brief Redraws the arrow; creates the line renderer on first use, as most soldiers land without an order.
	 * @param World World the soldier is in.
	 * @param From Where the soldier hangs now.
	 * @param Destination Ground location he will walk to.
	 */
	void Show(UWorld& World, const FVector& From, const FVector& Destination);
	void Hide();
	void Destroy();

	/** @return Number of line pieces on screen, the arrow head included; zero while hidden. */
	int32 GetShownLineCount() const;

private:
	// Registered with the world rather than the soldier, who sways; its lines stay until flushed.
	UPROPERTY(Transient)
	TObjectPtr<ULineBatchComponent> M_Lines = nullptr;
};
