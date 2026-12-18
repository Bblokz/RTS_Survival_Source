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

	/**
	 * @brief The local viewer's camera alone, read at the moment of the call. For everything that is shown or
	 * heard on this machine only: what a player on another machine looks at does not count for it.
	 * @param LocalViewer Controller whose camera is the local view; without it or its camera manager the list is empty.
	 * @return A list with the local view as its only entry, valid until the next call of either refresh.
	 */
	const FRTSPlayerViewList& RefreshAndGetLocalView(const ACPPController* LocalViewer);

	/**
	 * @brief Stores where the camera of a player on another machine looks, as that machine reported it.
	 * It replaces that player's last view and stays until it is cleared.
	 * @param Player Owner index of that player.
	 * @return False for an invalid player; nothing is stored then.
	 */
	bool SetRemotePlayerView(int32 Player, const FRTSPlayerView& View);

	/**
	 * @brief Stores the view of a player on another machine in the first place no such view holds.
	 * @return The place it was stored in, for the later SetRemotePlayerView and ClearRemotePlayerView calls;
	 * RTSPlayers::NeutralOwner when every place is taken, nothing is stored then.
	 */
	int32 AddRemotePlayerView(const FRTSPlayerView& View);

	/** @brief Forgets the view of a player on another machine, for example when that player leaves. */
	void ClearRemotePlayerView(int32 Player);

	/** @return How many players on other machines have a stored view; zero in a single-player game. */
	int32 GetNumRemoteViews() const { return M_NumRemoteViews; }

	/**
	 * @return Whether a player on another machine may have the location on screen: it lies in a cone that holds
	 * the corners of that player's screen, or close to that player's camera in any direction (the rule the local
	 * view has for units close by).
	 */
	bool GetIsInAnyRemoteView(const FVector& Location) const;

private:
	// Index 0 is the local viewer's camera; it is the only entry while one player is served.
	FRTSPlayerViewList M_PlayerViews;

	// Index = owner index. Only the entries flagged in bM_HasRemoteView are in use.
	FRTSPlayerView M_RemoteViews[RTSPlayers::PlayerArraySize];
	// Index = owner index. Cosine of the angle between the camera's forward and a corner of its screen, a little
	// widened: FRTSPlayerView::CosHalfFov is half the width of the screen only.
	float M_RemoteCornerCos[RTSPlayers::PlayerArraySize] = {};
	bool bM_HasRemoteView[RTSPlayers::PlayerArraySize] = {};
	int32 M_NumRemoteViews = 0;

	void AppendRemoteViews();
	/** @return Whether the local viewer has a camera; the first entry of the list is filled from it then. */
	bool FillLocalView(const ACPPController* LocalViewer);
};
