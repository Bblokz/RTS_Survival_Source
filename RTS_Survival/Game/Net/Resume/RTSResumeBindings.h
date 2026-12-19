#pragma once

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#include "RTSResumeProviders.h"
#include "../Vision/RTSVisionResume.h"
#include "../Players/RTSOwnerWire.h"

struct FRTSMatchStart;
struct FRTSOrderResolver;
struct FRTSPlayerCommand;
struct FRTSOrderAddress;
class ACPPController;

/** @brief Bridge the installed S4 resolver, S5 publisher and S6 history without recreating either economy. */
struct FRTSResumeBindings final : IRTSResumeProviders
{
	explicit FRTSResumeBindings(FRTSMatchStart& Start);
	static bool Install(FRTSMatchStart& Start);
	static uint32 Submit(FRTSMatchStart& Start, ACPPController& Issuer, const FRTSPlayerCommand& Command);
	static bool LocalLookup(FRTSOrderResolver& Resolver, AActor* Actor, FRTSOrderAddress& Address);
	static uint8 EconomicOwner(UWorld& World, uint8 Driver);
	static void RefreshDelegated(FRTSMatchStart& Start);

	void FenceOrders(bool bClosed) override;
	uint32 LastCommitted() const override;
	void Rebind(const FRTSControlGrant& Grant) override;
	void ResetConnection(uint32 Generation) override;
	ERTSApplyResult Capture(ERTSSnapshotSection Section, FRTSSnapshotWriter& Writer) override;
	bool Start(ERTSSnapshotSection Section, bool bReplacement) override;
	bool Apply(const FRTSResumeRow& Row) override;
	ERTSApplyResult Resolve() override;
	bool Observe(uint8 Kind, uint64 Key, TArray<uint8>& Data) const override;

private:
	TWeakPtr<FRTSMatchStart> M_Context;
	ERTSSnapshotSection M_Section = ERTSSnapshotSection::Identity;
	FRTSVisionResume M_Vision;
	TArray<FOwnerPacket> M_Readback;
	TMap<uint64, uint64> M_Addresses;
	int32 M_Remaining = INDEX_NONE;
	int32 M_Page = 0;
	uint32 M_LastCommitted = 0;
#if RTS_WITH_MAP_TESTS
	uint64 M_LastWaitingKey = 0;
#endif
	bool bM_Mirrored = false;
	ERTSApplyResult BindActors(FRTSMatchStart& Context, FRTSSnapshotWriter& Writer);
	ERTSApplyResult Owner(FRTSMatchStart& Context, FRTSSnapshotWriter& Writer);
	bool ReadOwner(FRTSMatchStart& Context, const FRTSResumeRow& Row);
};
