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
	FString Status, Actions, Name;

	FString Proof(const FString& Challenge);
	void Pump(UWorld& World);
	void Update(UWorld& World, FRTSResumeSession* Session, bool bHost);
	void Remove(UWorld& World);
	void Fail();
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
