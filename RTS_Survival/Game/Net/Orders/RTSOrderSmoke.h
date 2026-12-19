#pragma once

#include "RTSOrderInbox.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

struct FRTSOrderSession;
struct FRTSMatchStart;

/** @brief Drive admitted inputs from authored test actors and sample the authoritative world around dispatch. */
struct FRTSOrderSmoke
{
#if RTS_WITH_MAP_TESTS
	bool bEnabled = false;
	int32 Step = 0;
	double Due = 0;
	TArray<TWeakObjectPtr<AActor>> Formation;
	TWeakObjectPtr<AActor> Ordinary;
	void Install();
	void Report(UWorld& World, const TCHAR* Phase, const FRTSOrderReceipt& Result) const;
	void CheckLimiter(FRTSMatchStart& Start) const;
	void Tick(FRTSMatchStart& Start, FRTSOrderSession& Session);
	static void Observe(UWorld& World, FRTSOrderSession& Session, const FRTSOrderWork& Work, bool bAfter);
#endif
};
