#pragma once

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#if RTS_WITH_MAP_TESTS
#include "../../Players/RTSOwnerPublisher.h"
#include "../../Players/RTSOwnerMirror.h"
#include "RTSOwnerSmoke.h"

struct FRTSStartSmoke;

/** @brief Exercise a permanent guest wallet and the private transport without loading a gameplay HUD. */
struct FRTSWalletProbe
{
	void Step(UWorld& World, FRTSStartSmoke& Smoke);
	void Pump(TFunctionRef<bool(ERTSControl, const FRTSStartWire&)> Send);
	/** @brief Compare actual applied wallet revisions on both endpoints after one broken delta.
	 * @param Smoke Shared sequence writer.
	 * @param Kind Owner packet after direction check.
	 * @param Body Opened payload.
	 * @param bHost True at the publisher.
	 * @return False on a protocol failure.
	 */
	bool Receive(FRTSStartSmoke& Smoke, ERTSControl Kind, FRTSStartWire& Body, bool bHost);
private:
	FRTSOwnerPublisher M_Publisher;
	FRTSOwnerMirror M_Mirror;
	FRTSOwnerSmoke M_Fault;
	TOptional<FOwnerPacket> M_Waiting;
	bool bM_SawAlly = false;
	bool bM_Failed = false;
};
#endif
