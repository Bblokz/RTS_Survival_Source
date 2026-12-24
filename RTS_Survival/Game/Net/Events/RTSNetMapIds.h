// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "UObject/ObjectKey.h"

struct FActorSpawnParameters;

/** @brief Reserve startup identities before release so seeded spawns and removals cannot change later addresses. */
struct FRTSNetMapIds
{
	static FRTSNetMapIds* Get(const UWorld* World);
	static uint32 Find(const AActor& Actor);
	/** @brief Host: from its first damage on, a placed prop with a health bar is told like a unit's health. */
	static void PollDamagedProp(const AActor& Actor);
	static AActor* Resolve(UWorld& World, uint32 Id);
	static uint32 SortAndHash(TArray<FString>& Keys);
	static bool GetProxyPlan(const AActor& Proxy, FSoftObjectPath& Path);
	static void WatchProxy(AActor& Proxy);
	static void NoteProxyChild(const AActor& Proxy, AActor& Child);
	// Capture spawn identities before the initial channel arrives, but only use them after negotiation.
	bool bEventsActive = false;
	bool CanCaptureIdentities() const { return bEventsActive || bM_AwaitingMode; }
	void SetClientMode(bool bEnabled);
	bool WaitingForVerification() const { return bEventsActive && not bRejected && not bVerified; }
	bool bRejected = false;
	bool bVerified = false;
	double StartedAt = 0.;
	void Start(UWorld& World);
	void Finish(UWorld& World);
	/** @brief Reserve generated identities before seeded gameplay can change the world.
	 * @param World Loaded match world.
	 * @param Seed Authored landscape seed.
	 * @param Keys Canonical keys for the setup digest.
	 * @return First ambiguous or incomplete placement, empty on success.
	 */
	FString Freeze(UWorld& World, int32 Seed, TArray<FString>& Keys);
	/** @brief Bind before a child can raise gameplay events.
	 * @param Params Spawn parameters consumed synchronously by the world.
	 * @param Parent Placed proxy or spline.
	 * @param Ordinal Authored point index or zero for a proxy.
	 */
	static void PrepareChild(FActorSpawnParameters& Params, const AActor& Parent, int32 Ordinal);
	bool BindingsComplete() const { return M_Expected.IsEmpty() && not bRejected; }
	void StopWatching();
	int32 Count = INDEX_NONE;
	uint32 Checksum = 0;
	TArray<TWeakObjectPtr<AActor>> Actors;
	TArray<uint32> PollIds;
private:
	friend struct FRTSLiveFixture;
	friend struct FRTSNetSmokeFight;
	friend class FRTSStartInventoryTest;
	friend class FRTSNetReviewWorldTest;
	TMap<FObjectKey, uint32> M_Ids;
	TMap<FObjectKey, FString> M_ProxyNames;
	// Reserve the same sorted slot whether the selected class loads, fails or is replicated.
	TMap<FString, uint32> M_ProxySlots;
	TArray<TWeakObjectPtr<AActor>> M_Proxies;
	bool bM_AwaitingMode = false;
	FObjectKey M_World;
	FDelegateHandle M_SpawnHandle;
	TMap<FObjectKey, int32> M_NextOrdinal;
	TMap<FObjectKey, FString> M_SplineKeys;
	static void NoteSplineChild(AActor* Actor);
	void Build(UWorld& World);
	void Publish(const TMap<FString, AActor*>& ByName, bool bHost);
	/** @brief Keep ordinals independent of spawn success and actor naming.
	 * @param ByName Pending table before sorting.
	 * @param Parent Stable level and actor key.
	 * @param Child Selected class or an empty proxy.
	 * @param Points Authored placement count.
	 * @return False for duplicate keys.
	 */
	bool ReserveChildren(TMap<FString, AActor*>& ByName, const FString& Parent, UClass* Child, int32 Points);
	bool bM_Frozen = false;
	TMap<FString, FString> M_Expected;
	TMap<FObjectKey, FSoftObjectPath> M_ProxyPlans;
};
