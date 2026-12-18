// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "UObject/ObjectKey.h"

/** @brief Freeze startup identities once seeded actors exist so removal cannot change a later address. */
struct FRTSNetMapIds
{
	static FRTSNetMapIds* Get(const UWorld* World);
	static uint32 Find(const AActor& Actor);
	static AActor* Resolve(UWorld& World, uint32 Id);
	static uint32 SortAndHash(TArray<FString>& Keys);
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
	void StopWatching();
	int32 Count = INDEX_NONE;
	uint32 Checksum = 0;
	TArray<TWeakObjectPtr<AActor>> Actors;
	TArray<uint32> PollIds;
private:
	friend struct FRTSNetSmokeFight;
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
};
