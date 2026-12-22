#pragma once

#include "CoreMinimal.h"

class ACPPController;
class APlayerState;
class UCanvas;

/** @brief Tells both co-op players that the match is paused and who paused it. */
struct FRTSPauseNotice
{
	/**
	 * @brief Drawn every frame, also while the world stands still.
	 * @param Canvas Screen of the local player.
	 * @param Viewer Local player.
	 * @param OtherName Name of the other player; may be empty after a restart of the game.
	 */
	void Draw(UCanvas& Canvas, const ACPPController& Viewer, const FString& OtherName);

private:
	TWeakObjectPtr<const APlayerState> M_Pauser;

	/** @brief The other player hears nothing from the pause key itself, and would have no camera while paused. */
	static void OnOtherPlayerChangedPause(const ACPPController& Viewer, bool bPaused);
	static FText Describe(const ACPPController& Viewer, const APlayerState& Pauser, const FString& OtherName);
};
