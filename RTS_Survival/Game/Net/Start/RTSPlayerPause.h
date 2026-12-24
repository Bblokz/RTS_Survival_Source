#pragma once

#include "../Players/RTSPauseNotice.h"
#include "RTSStartWire.h"

class ACPPController;
class APlayerController;
class APlayerState;
class UWorld;
enum class ERTSPauseGameOptions : uint8;
struct FRTSMatchStart;

/**
 * What a player wants, never "toggle": two requests in the same moment then end in one of the wanted states.
 * The values travel from guest to host.
 */
enum class ERTSPauseWish : uint8
{
	None = 0,
	Pause = 1,
	// Ends any pause, whoever started it.
	Resume = 2,
	// Closing a menu ends only the pause of the player who had it open.
	ResumeOwn = 3
};

/** What the paused world looks like. Kept apart from the world so the rule can be tested alone. */
struct FRTSPauseFacts
{
	bool bWorldPaused = false;
	// The match start and a lost connection pause with the class default, never with a player's state.
	bool bRealPauser = false;
	bool bReleased = false;
	bool bReconnecting = false;
	// Opening, film or finished match.
	bool bCoopBlocked = false;
};

/** Pure rules of a pause that two players share. */
struct FRTSPauseRules
{
	static bool IsPlayerPause(const FRTSPauseFacts& Facts);
	/** @return Whether the pause itself stops orders. Single player gives orders while paused, so a player pause does not. */
	static bool HoldsOrders(const FRTSPauseFacts& Facts);
	static ERTSPauseWish Wanted(ERTSPauseGameOptions Option, bool bPaused);
	/** @return The one wish left to send when the previous one is still waiting for the link. */
	static ERTSPauseWish Merge(ERTSPauseWish Unsent, ERTSPauseWish Next);
	/**
	 * @brief The host decides with its own state at arrival, so late and crossing wishes are harmless.
	 * @param Wish State the player asks for.
	 * @param bPaused A real player's pause is on.
	 * @param bOwnPause The asking player started it.
	 * @param bMayPause No film, menu lock or finished match forbids a new pause.
	 * @return Pause, Resume, or None when nothing changes.
	 */
	static ERTSPauseWish Decide(ERTSPauseWish Wish, bool bPaused, bool bOwnPause, bool bMayPause);
	static FRTSStartWire Write(ERTSPauseWish Wish);
	static bool Read(FRTSStartWire& Body, ERTSPauseWish& Wish);
};

/** @brief One per match on both machines, owned by FRTSMatchStart. The host decides, both sides follow the replicated pauser. */
struct FRTSPlayerPause
{
	/** @return The player who paused the world, or null while it runs or is held by the match itself. */
	static const APlayerState* Pauser(const UWorld& World);
	static FRTSPauseFacts Facts(const FRTSMatchStart& Start);

	/** @return False outside a match, where the controller pauses as in single player. */
	static bool Route(ACPPController& Controller, ERTSPauseGameOptions Option);

	/** @return False for a malformed message. A refused wish is not an error. */
	bool Receive(FRTSMatchStart& Start, FRTSStartWire& Body);
	void Pump(TFunctionRef<bool(ERTSControl, const FRTSStartWire&)> Send);

	/** @brief Once per frame, also while paused: menus, voice and notice follow the pause whoever started it. */
	void Follow(const FRTSMatchStart& Start, UWorld& World);

	/** @brief Every frame in which the match itself holds the world. A lost guest must not leave its pause behind. */
	void OnHeld(const FRTSMatchStart& Start, UWorld& World);
	void Close();

private:
	FRTSPauseNotice M_Notice;
	TWeakObjectPtr<const APlayerState> M_LastPauser;
	bool bM_LastWasOwn = false;

	// Host only. The engine hands the pause of a destroyed controller to another player, so the pauser alone cannot tell.
	bool bM_GuestStarted = false;

	// Guest only: a wish waiting for the link, and the state expected until the host's answer replicates.
	ERTSPauseWish M_Unsent = ERTSPauseWish::None;
	bool bM_Expected = false;
	double M_ExpectedUntil = 0;

	void Request(FRTSMatchStart& Start, UWorld& World, ACPPController& Controller, ERTSPauseGameOptions Option);
	void QueueForHost(ERTSPauseWish Wish, bool bPausedByOther);
	static bool AllowedHere(const ACPPController& Controller, ERTSPauseGameOptions Option, ERTSPauseWish Wish);
	/**
	 * @brief Only the host gets here.
	 * @param Start Released match.
	 * @param World World to pause.
	 * @param Asker Controller of the asking player; its state becomes the pauser both machines name.
	 * @param Wish State the player asks for.
	 * @param bMayPause Result of the checks for a new pause.
	 */
	void Apply(const FRTSMatchStart& Start, UWorld& World, APlayerController& Asker, ERTSPauseWish Wish, bool bMayPause);
	/** @brief The controller's own flag is what the menus and placement tools read. */
	static void SetLocal(ACPPController& Viewer, UWorld& World, bool bPaused, bool bAnnounce);
	void LogChange(const FRTSMatchStart& Start, const APlayerState* Current, bool bOwnPause);
	void ShowNotice(const FRTSMatchStart& Start, UWorld& World, ACPPController& Viewer, bool bOwnPause);
};
