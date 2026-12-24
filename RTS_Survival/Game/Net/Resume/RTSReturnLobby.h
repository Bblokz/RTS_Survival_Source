#pragma once

#include "RTSReconnectCoordinator.h"
#include "RTSReturnSeat.h"

class SWidget;
class URTSLobbyService;
struct FRTSResumeSession;
struct FRTSMatchStart;
struct FWorldContext;

/** @brief Owned by the lobby through pending net game, world teardown and retry travel. */
struct FRTSReturnLobby : TSharedFromThis<FRTSReturnLobby>
{
	TSharedPtr<FRTSReturnSeat> Seat = MakeShared<FRTSReturnSeat>();
	TSharedPtr<SWidget> Overlay;
	TSharedPtr<struct FRTSResumeSmoke> Smoke;
	TWeakObjectPtr<UWorld> ShownIn;
	FRTSReturnRetry Retry;
	int64 Timeout = 0, RetryUntil = 0;
	bool bRetrying = false, bTryPending = false;
	// Whether a return travel was started since the loss, and whether anything answered the latest one.
	bool bAttempted = false, bAnswered = false;
	FString Status, Actions, Name;

	FString Proof(const FString& Challenge);
	void Pump(UWorld& World);
	void Update(UWorld& World, FRTSResumeSession* Session, bool bHost);
	void Remove(UWorld& World);
	void Fail();
	/**
	 * @brief The engine tells its clients when it shuts the host's match down. A refused return uses the same message.
	 * @return True when that message came over the match itself: there is nothing left to return to.
	 */
	bool ClosedByHost() const;
	/** @brief Note whether the machine we travel to replies at all. */
	void WatchAnswer(UWorld& World);
	/** @brief Consume disconnects after the result so only the viewer's own menu choice leaves the map.
	 * @param Start Match associated with the failure.
	 * @param Context Engine travel queue for this world, if available.
	 * @return True when the lobby should skip both retry and automatic leave.
	 */
	static bool KeepDebrief(const FRTSMatchStart* Start, FWorldContext* Context);
	void Released();
	static bool Remember(UWorld& World, FRTSReturnSeat& Seat);
	static bool Travel(UWorld& World, const FRTSReturnSeat& Seat);
};
