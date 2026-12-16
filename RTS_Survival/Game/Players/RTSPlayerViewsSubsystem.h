// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTSPlayers.h"
#include "Subsystems/WorldSubsystem.h"
#include "RTSPlayerViewsSubsystem.generated.h"

class ACPPController;

/**
 * @brief What one player's camera looks at, reduced to the numbers the view cone test of URTSOptimizer reads.
 */
struct FRTSPlayerView
{
	FVector Location = FVector::ZeroVector;
	// Unit vector the camera looks along.
	FVector Forward = FVector::ForwardVector;
	// Cosine of half the camera's field of view angle.
	float CosHalfFov = 0.f;
};

/**
 * @brief The views of all players this simulation serves, stored inline so a query allocates nothing.
 */
struct FRTSPlayerViewList
{
	FRTSPlayerView Views[RTSPlayers::MaxPlayers];
	// Entries in use, counted from index 0. With no entry nobody's view is known.
	int32 NumViews = 0;
};

/**
 * @brief Holds the views of all players this simulation serves; URTSOptimizer asks it whether any player sees a unit.
 * The local viewer's camera fills the first entry; with one player that is the only entry.
 */
UCLASS()
class URTSPlayerViewsSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	/**
	 * @brief Reads the local viewer's camera into the first entry at the moment of the call, so every query tests
	 * against the camera as it is right then.
	 * @param LocalViewer Controller whose camera is the local view; without it or its camera manager the list is empty.
	 * @return All views, valid until the next call. An empty list means the views are unknown, not that nobody looks.
	 */
	const FRTSPlayerViewList& RefreshLocalViewAndGetViews(const ACPPController* LocalViewer);

private:
	// Index 0 is the local viewer's camera; it is the only entry while one player is served.
	FRTSPlayerViewList M_PlayerViews;
};
