#pragma once

#include "RTS_Survival/Game/Net/Smoke/M3/RTSSlotSmoke.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#include "RTSVisionSmoke.h"
#include "CoreMinimal.h"
#include "TimerManager.h"

class ARTSNetStateChannel;
struct FRTSNetEvent;
struct FRTSReadyReport;
struct FRTSStartFailure;

/** @brief Scope the S1 scenario and independent simulation observations to this run and world. */
struct FRTSStartSmoke
{
	void Install(UWorld& World, bool bHost);
	void Stop();
	void Sample(UWorld& World, int64 Now);
	bool HoldAfterGuest() const { return bM_Host && M_Hold > 0; }
	bool HoldComplete(int64 Now, int64 Loaded);
	void Inject(FRTSReadyReport& Report) const;
	void Report(const FRTSReadyReport& Report);
	void Ping();
	void Prepared(uint32 Seed);
	void Commit(int64 Instant);
	void Release(int64 Now, int64 Instant);
	void Begun(UWorld& World);
	void StartupPhase(const TCHAR* Name) const;
	void TickZero(ARTSNetStateChannel& Stream, bool bEvents);
	static bool Play(const ARTSNetStateChannel& Stream, const FRTSNetEvent& Event);
	void Refuse(UWorld& World, const FRTSStartFailure& Reason);
	void StepSlots(UWorld& World);
#if RTS_WITH_MAP_TESTS
	TSharedPtr<struct FRTSWalletProbe> Wallet;
	TSharedPtr<struct FRTSLiveFixture> Live;
	bool Measuring() const
	{
		return not M_Run.IsEmpty();
	}
#endif
	void CheckOrderGuard(UWorld& World);
	void GuardReceipt(const struct FRTSOrderReceipt& Result);
	void StepVision(UWorld& World, uint64 SimulationMs);
private:
	friend struct FRTSOrderSmoke;
	friend struct FRTSWalletProbe;
	friend struct FRTSOwnerSmoke;
	FRTSVisionSmoke M_VisionSmoke;
	FRTSSlotSmoke M_SlotSmoke;
	TWeakObjectPtr<UWorld> M_World;
	FDelegateHandle M_Spawn, M_Begin, M_SyncLoad;
	FTimerHandle M_Timer;
	FString M_Run, M_Case, M_Fault;
	int32 M_Sequence = 0, M_Begins = 0, M_Spawns = 0, M_Fires = 0;
	int64 M_Last = 0, M_Hold = 0, M_Release = 0;
	bool bM_Host = false, bM_Ping = false, bM_Held = false;
	TMap<TWeakObjectPtr<UPrimitiveComponent>, FTransform> M_Physics;
	TArray<TWeakObjectPtr<class URadixitePoolCrystalsComponent>> M_Pools;
	void Observe(AActor& Actor);
	void Spawned(AActor* Actor);
	void Row(const TCHAR* Check, const FString& Expected, const FString& Observed, const FString& Extra = FString());
};
