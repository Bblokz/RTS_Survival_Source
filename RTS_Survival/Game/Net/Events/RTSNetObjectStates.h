// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "RTS_Survival/Game/Net/Events/RTSNetEventTypes.h"
#include "RTS_Survival/Game/Net/State/RTSNetWorldRecords.h"
#include "UObject/ObjectKey.h"

class ARTSNetStateChannel;

struct FRTSNetFacetKey
{
	uint64 Address;
	uint8 Facet;
	bool operator==(const FRTSNetFacetKey& Other) const
	{
		return Address == Other.Address && Facet == Other.Facet;
	}
	friend uint32 GetTypeHash(const FRTSNetFacetKey& Key)
	{
		return HashCombineFast(GetTypeHash(Key.Address), Key.Facet);
	}
	static bool Newer(const uint16 Version, const uint16 Previous)
	{
		return int16(Version - Previous) > 0;
	}
	static bool FromEvent(const FRTSNetEvent& Event, FRTSNetFacetKey& Key, uint16& Version);
};

struct FRTSNetObjectFeed
{
	TMap<FRTSNetFacetKey, uint16> Known;
	TMap<FRTSNetFacetKey, TSet<uint16>> InFlight;
	TMap<TPair<FObjectKey, uint8>, uint16> SoldierFacets;
	bool bInitial = true;
	TSet<TPair<FObjectKey, uint8>> Dirty;
	void Track(const FRTSNetEvent& Event);
	void Finish(const FRTSNetEvent& Event, bool bDelivered);
	bool Needs(const FRTSNetFacetKey& Key, uint16 Version) const;
};

struct FRTSNetObjectStates
{
	static void Resync(ARTSNetStateChannel& Channel);
	static void Note(const AActor& Actor, uint8 Facet, TConstArrayView<uint8> Bytes);
	static void Feed(ARTSNetStateChannel& Channel);
private:
	friend struct FRTSNetSmokeFight;
	friend class FRTSNetReviewWorldTest;
	struct FSnapshot
	{
		TWeakObjectPtr<const AActor> Actor;
		FRTSNetWorldRecord Record;
	};
	TMap<FObjectKey, TMap<uint8, FSnapshot>> M_Snapshots;
	void QueueBaseline(FRTSNetObjectFeed& FeedState) const;
	void PruneOne();
	TArray<FObjectKey> M_PruneKeys;
	int32 M_PruneIndex = 0;
	bool Offer(ARTSNetStateChannel& Channel, FSnapshot& Snapshot);
};

struct FRTSNetClientObjectStates
{
	friend struct FRTSResumeStream;
	void Queue(const FRTSNetWorldRecord& Record);
	void Draw(const ARTSNetStateChannel& Channel);
	bool Accept(const FRTSNetEvent& Event);
	bool DeferGap(const FRTSNetEvent& Event);
	void PlayReady(ARTSNetStateChannel& Channel);
	int32 Waiting() const
	{
		return M_Deferred.Num() + M_Pending.Num();
	}
private:
	struct FPending
	{
		FRTSNetWorldRecord Record;
		double Due = 0;
	};
	friend class FRTSNetReviewWorldTest;
	void RecordApplied(FRTSNetFacetKey Key, uint16 Version);
	TMap<FRTSNetFacetKey, uint16> M_Applied;
	TMap<TPair<FObjectKey, uint8>, uint16> M_SoldierFacets;
	TArray<FPending> M_Pending;
	TArray<FRTSNetEvent> M_Deferred;
	double M_Render = 0.;
	bool bM_Recheck = true;
	bool Apply(const ARTSNetStateChannel& Channel, const FPending& Pending);
};
