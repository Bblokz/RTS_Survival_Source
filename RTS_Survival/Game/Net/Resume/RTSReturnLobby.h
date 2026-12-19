#pragma once

#include "RTSReconnectCoordinator.h"
#include "RTSReturnSeat.h"

class SWidget;
class URTSLobbyService;
struct FRTSResumeSession;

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
	void Released();
	static bool Remember(UWorld& World, FRTSReturnSeat& Seat);
	static bool Travel(UWorld& World, const FRTSReturnSeat& Seat);
};
