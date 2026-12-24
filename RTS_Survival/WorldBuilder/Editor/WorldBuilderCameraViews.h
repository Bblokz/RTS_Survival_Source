// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderShot.h"
#include "WorldBuilderViewOptions.h"

/** The views of a map that the player keeps under F1 to F4. They are in the settings of the player, not in the map file. */
namespace WorldBuilderCameraViews
{
	constexpr int32 SlotCount = 4;

	/** @return The view as one line of the settings file. */
	FString ToText(const FWorldBuilderView& View);
	/** @return Nothing when the line is damaged. */
	TOptional<FWorldBuilderView> FromText(const FString& Text);

	void Keep(const FGuid& MapId, int32 Slot, const FWorldBuilderView& View);
	TOptional<FWorldBuilderView> Find(const FGuid& MapId, int32 Slot);
	/** Takes the views of a map out of the settings. */
	void Forget(const FGuid& MapId);
}

/** Moves the camera smoothly to a view that was kept. */
struct FWorldBuilderCameraFlight
{
	void Start(const FWorldBuilderView& From, const FWorldBuilderView& To);
	void Stop() { bM_IsFlying = false; }
	bool GetIsFlying() const { return bM_IsFlying; }
	/** @return Where the camera is after this much more time. */
	FWorldBuilderView Advance(float DeltaSeconds);

private:
	FWorldBuilderView M_From;
	FWorldBuilderView M_To;
	float M_Seconds = 0.f;
	bool bM_IsFlying = false;
};

/** How the player looked at a map, for when the same map opens again after a test match. */
struct FWorldBuilderKeptView
{
	FGuid MapId;
	FWorldBuilderViewOptions Options;

	/** @return The options for a map; another map starts with all of its layers. */
	FWorldBuilderViewOptions GetFor(const FGuid& OpenedMap) const;
};
