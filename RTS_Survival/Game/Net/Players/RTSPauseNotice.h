#pragma once

#include "CoreMinimal.h"

class ACPPController;
class UW_PauseNotice;

/** @brief Tells both co-op players that the match is paused and who paused it. FRTSPlayerPause drives it. */
struct FRTSPauseNotice
{
	/**
	 * @brief Called every frame of a player pause, so it survives anything that clears the viewport.
	 * @param Viewer Local player.
	 * @param Who Line from Describe.
	 * @param Hint How to continue; may be empty.
	 */
	void Show(ACPPController& Viewer, const FText& Who, const FText& Hint);
	void Hide();

	/**
	 * @brief Falls back to the role when the name is unknown, for example after a restart of the game.
	 * @param bOwnPause The viewer paused.
	 * @param bViewerIsHost Tells which role the other player has.
	 * @param OtherName Name of the other player; may be empty.
	 * @return Second line of the notice.
	 */
	static FText Describe(bool bOwnPause, bool bViewerIsHost, const FString& OtherName);

private:
	// The viewport keeps the shown widget alive.
	TWeakObjectPtr<UW_PauseNotice> M_Widget;
};
