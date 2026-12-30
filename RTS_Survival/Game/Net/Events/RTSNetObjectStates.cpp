// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Game/Net/Events/RTSNetObjectStates.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Net/PDMergeReplication.h"

#include "RTS_Survival/Game/Net/Events/RTSNetEventPlayers.h"
#include "RTS_Survival/Game/Net/Events/RTSNetClientDeaths.h"
#include "Engine/GameInstance.h"
#include "../Garrison/RTSGarrison.h"
#include "../Start/RTSMatchStart.h"

#if RTS_WITH_MAP_TESTS
namespace RTSWindowProof
{
	void Report(const FRTSNetWorldRecord& Record, const TArray<uint8>& Body)
	{
		if (Body.Num() != 6)
		{
			return;
		}
		const uint32 Id = Body[0] | (uint32(Body[1]) << 8) | (uint32(Body[2]) << 16) | (uint32(Body[3]) << 24);
		UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE LIVE window soldier=%llu version=%u building=%u socket=%u at=%lld"),
			Record.Address, uint32(Record.Version), Id, uint32(Body[4]) | (uint32(Body[5]) << 8), RTSStart::Now());
	}
}
#endif
#include "Engine/World.h"
#include "RTS_Survival/Game/Net/State/RTSNetMatchBootstrap.h"
#include "RTS_Survival/Game/Net/State/RTSNetStateChannel.h"

bool FRTSNetFacetKey::FromEvent(const FRTSNetEvent& Event, FRTSNetFacetKey& Key, uint16& Version)
{
	Key.Address = Event.Address.Key();
	if (Event.Type == ERTSNetEventType::Death && Event.Address.Kind == ERTSNetAddressKind::Map)
	{
		Key.Facet = uint8(ERTSNetFacet::Dead);
		Version = 1;
		return true;
	}
	constexpr int32 PrefixSize = 3;
	if (Event.Type != ERTSNetEventType::Break || Event.Size < PrefixSize)
	{
		return false;
	}
	Key.Facet = Event.Body[0];
	Version = Event.Body[1] | (uint16(Event.Body[2]) << 8);
	return true;
}

void FRTSNetObjectFeed::Track(const FRTSNetEvent& Event)
{
	FRTSNetFacetKey Key;
	uint16 Version = 0;
	if (FRTSNetFacetKey::FromEvent(Event, Key, Version))
	{
		InFlight.FindOrAdd(Key).Add(Version);
	}
}

void FRTSNetObjectFeed::Finish(const FRTSNetEvent& Event, const bool /*bDelivered*/)
{
	FRTSNetFacetKey Key;
	uint16 Version = 0;
	if (not FRTSNetFacetKey::FromEvent(Event, Key, Version))
	{
		return;
	}
	if (auto* const Versions = InFlight.Find(Key))
	{
		Versions->Remove(Version);
		if (Versions->IsEmpty())
		{
			InFlight.Remove(Key);
		}
	}
	// Admission only confirms the envelope. Known advances when the reliable baseline is queued.
}

bool FRTSNetObjectFeed::Needs(const FRTSNetFacetKey& Key, const uint16 Version) const
{
	const auto* const Waiting = InFlight.Find(Key);
	const auto* const Previous = Known.Find(Key);
	return (not Previous || *Previous != Version) && (not Waiting || not Waiting->Contains(Version));
}

void FRTSNetObjectStates::Resync(ARTSNetStateChannel& Channel)
{
	// Every changed facet already has either an outstanding Dirty entry or a reliable
	// world record. Resetting the event window cancels neither the records nor client
	// facet versions. Only the unreliable transport's in-flight claims have expired.
	Channel.M_ObjectFeed.InFlight.Reset();
}

void FRTSNetObjectStates::Note(const AActor& Actor, const uint8 Facet, const TConstArrayView<uint8> Bytes)
{
	const auto* const Host = FRTSNetHostEvents::Find(Actor.GetWorld());
	if (not Host || Bytes.Num() > FRTSNetWorldRecordWire::MaxBodyBytes || Facet > uint8(ERTSNetFacet::Training))
	{
		return;
	}
	auto& Objects = Actor.GetWorld()->GetGameInstance()->GetSubsystem<URTSNetMatchBootstrap>()->Objects;
	if (not Objects.M_Snapshots.Contains(FObjectKey(&Actor)))
	{
		Objects.M_PruneKeys.Add(FObjectKey(&Actor));
	}
	auto& Snapshot = Objects.M_Snapshots.FindOrAdd(FObjectKey(&Actor)).FindOrAdd(Facet);
	Snapshot.Actor = &Actor;
	auto& Record = Snapshot.Record;
	Record.Facet = Facet;
	++Record.Version;
	Record.Body.Reset();
	Record.Body.Append(Bytes.GetData(), Bytes.Num());
	const uint32 MapId = FRTSNetMapIds::Find(Actor);
	const FRTSNetAddress Address = MapId ? FRTSNetAddress{MapId, ERTSNetAddressKind::Map} : Host->AddressOf(Actor);
	Record.Address = Address.Key();
	for (const auto& Weak : Host->M_Channels)
	{
		if (auto* const Channel = Weak.Get(); Channel && Channel->bM_EventsEnabled && not Channel->bM_HasWireMismatch)
		{
			Channel->M_ObjectFeed.Dirty.Add(TPair<FObjectKey, uint8>(FObjectKey(&Actor), Facet));
		}
	}
	FRTSNetSmokeEventLines::Object(Actor.GetWorld(), Address, Facet, FCrc::MemCrc32(Bytes.GetData(), Bytes.Num()));
}

bool FRTSNetObjectStates::Offer(ARTSNetStateChannel& Channel, FSnapshot& Snapshot)
{
	auto& FeedState = Channel.M_ObjectFeed;
	auto& Record = Snapshot.Record;
	const AActor* const Actor = Snapshot.Actor.Get();
	const bool bSoldierFacet = Record.Facet == uint8(ERTSNetFacet::SoldierWeapon)
		|| Record.Facet == uint8(ERTSNetFacet::Parachute) || Record.Facet == uint8(ERTSNetFacet::Garrison);
	if (bSoldierFacet || not Record.Address)
	{
		if (not Actor)
		{
			return true;
		}
		const auto Address = Channel.EventAddress(*Actor);
		if (not Address.Id || (bSoldierFacet && Address.Kind != ERTSNetAddressKind::Soldier))
		{
			// A corpse can outlast its roster slot indefinitely during a frozen rejoin.
			return bSoldierFacet && not const_cast<AActor*>(Actor)->IsUnitAlive();
		}
		Record.Address = Address.Key();
	}
	if ((Record.Address & 3) == uint8(ERTSNetAddressKind::Runtime)
		&& not Channel.M_RuntimeActorFeed.WasTold(uint32(Record.Address >> 2)))
	{
		return not Actor;
	}
	const FRTSNetFacetKey Key{Record.Address, Record.Facet};
	if (bSoldierFacet)
	{
		const TPair<FObjectKey, uint8> Identity(FObjectKey(Actor), Record.Facet);
		if (FeedState.SoldierFacets.Contains(Identity) && FeedState.SoldierFacets.FindRef(Identity) == Record.Version)
		{
			return true;
		}
		FeedState.SoldierFacets.Add(Identity, Record.Version);
		Record.Generation = FRTSNetRosterGeneration::ToWire(Channel.GetHostSquads().GetRoster().GetGeneration());
	}
	else if ((FeedState.Known.Contains(Key) && FeedState.Known.FindRef(Key) == Record.Version)
		|| (Channel.bM_MapMismatch && (Record.Address & 3) == uint8(ERTSNetAddressKind::Map)))
	{
		return true;
	}
	Channel.M_HostWorldRecords.AddObjectState(Record);
#if RTS_WITH_MAP_TESTS
	if (Record.Facet == uint8(ERTSNetFacet::Garrison))
	{
		RTSWindowProof::Report(Record, Record.Body);
	}
#endif
	FeedState.Known.Add(Key, Record.Version);
	return true;
}

void FRTSNetObjectStates::Feed(ARTSNetStateChannel& Channel)
{
	auto* const Game = Channel.GetWorld()->GetGameInstance();
	auto* const Boot = Game ? Game->GetSubsystem<URTSNetMatchBootstrap>() : nullptr;
	if (not Boot)
	{
		return;
	}
	auto& Objects = Boot->Objects;
	auto& FeedState = Channel.M_ObjectFeed;
	if (FeedState.bInitial)
	{
		Objects.QueueBaseline(FeedState);
	}
	for (auto It = FeedState.Dirty.CreateIterator(); It; ++It)
	{
		auto* const Facets = Objects.M_Snapshots.Find(It->Key);
		auto* const Snapshot = Facets ? Facets->Find(It->Value) : nullptr;
		if (not Snapshot || Objects.Offer(Channel, *Snapshot))
		{
			It.RemoveCurrent();
		}
	}
	PDMerge::Net::FeedReplication(Channel, Channel.M_HostWorldRecords, Channel.ReturnBlocked());
	Objects.PruneOne();
}

void FRTSNetObjectStates::QueueBaseline(FRTSNetObjectFeed& FeedState) const
{
	for (const auto& Pair : M_Snapshots)
	{
		for (const auto& Facet : Pair.Value)
		{
			FeedState.Dirty.Add(TPair<FObjectKey, uint8>(Pair.Key, Facet.Key));
		}
	}
	FeedState.bInitial = false;
}

void FRTSNetObjectStates::PruneOne()
{
	if (M_PruneKeys.IsEmpty())
	{
		return;
	}
	M_PruneIndex %= M_PruneKeys.Num();
	const FObjectKey Key = M_PruneKeys[M_PruneIndex];
	if (Key.ResolveObjectPtr())
	{
		++M_PruneIndex;
		return;
	}
	// Keep map tombstones for late joiners. Retired runtime ids and soldier stays never rejoin.
	auto* const Facets = M_Snapshots.Find(Key);
	if (Facets)
	{
		for (auto It = Facets->CreateIterator(); It; ++It)
		{
			if ((It.Value().Record.Address & 3) != uint8(ERTSNetAddressKind::Map))
			{
				It.RemoveCurrent();
			}
		}
		if (Facets->IsEmpty())
		{
			M_Snapshots.Remove(Key);
		}
	}
	M_PruneKeys.RemoveAtSwap(M_PruneIndex, 1, EAllowShrinking::No);
}

void FRTSNetClientObjectStates::Queue(const FRTSNetWorldRecord& Record)
{
	if (PDMerge::Net::IsMergeFacet(Record.Facet))
	{
		for (auto& Pending : M_Pending)
		{
			if (Pending.Record.Address == Record.Address && Pending.Record.Facet == Record.Facet)
			{
				if (PDMerge::Net::NewerMergeFacet(Record, Pending.Record))
				{
					Pending.Record = Record;
				}
				return;
			}
		}
		M_Pending.Add(FPending{Record, 0.});
		return;
	}
	constexpr double BreakGraceSeconds = 0.3;
	const auto Facet = ERTSNetFacet(Record.Facet);
	const bool bImmediate = Facet == ERTSNetFacet::SoldierWeapon || Facet == ERTSNetFacet::Parachute || Facet == ERTSNetFacet::Garrison || Facet == ERTSNetFacet::Amount
		|| Facet >= ERTSNetFacet::Canopies;
	M_Pending.Add(FPending{Record, M_Render + (bImmediate ? 0 : BreakGraceSeconds)});
}

bool FRTSNetClientObjectStates::DeferGap(const FRTSNetEvent& Event)
{
	FRTSNetFacetKey Key;
	uint16 Version = 0;
	if (Event.Type != ERTSNetEventType::Break || not FRTSNetFacetKey::FromEvent(Event, Key, Version))
	{
		return false;
	}
	const uint16 Previous = M_Applied.FindRef(Key);
	if (not FRTSNetFacetKey::Newer(Version, Previous) || uint16(Previous + 1) == Version)
	{
		return false;
	}
	// A later hole cannot replace an earlier hole. Wait for the missing delta or the complete record.
	M_Deferred.Add(Event);
	return true;
}

void FRTSNetClientObjectStates::PlayReady(ARTSNetStateChannel& Channel)
{
	if (M_Deferred.IsEmpty() || not bM_Recheck)
	{
		return;
	}
	const double Render = Channel.GetClientUnits().GetRenderHostSeconds();
	bM_Recheck = false;
	int32 Budget = Channel.M_ClientEvents.RemainingBudget();
	auto Work = MoveTemp(M_Deferred);
	for (const FRTSNetEvent& Event : Work)
	{
		const auto Target = Channel.ResolveEvent(Event);
		if (Target.bWait || Budget <= 0)
		{
			M_Deferred.Add(Event);
			bM_Recheck = true;
			continue;
		}
		if (not IsValid(Target.Actor))
		{
			continue;
		}
		const float Late = float(FMath::Max(0.0, Render - FRTSNetMoveBatch::GetHostSeconds(Event.StampMs)));
		const bool bExpired = Event.LifetimeMs() && Late * 1000 > Event.LifetimeMs();
		--Budget;
		Channel.PlayEvent(Event, Target.Actor, Late, bExpired);
	}
}

bool FRTSNetClientObjectStates::Accept(const FRTSNetEvent& Event)
{
	FRTSNetFacetKey Key;
	uint16 Version = 0;
	if (not FRTSNetFacetKey::FromEvent(Event, Key, Version))
	{
		return true;
	}
	const auto* const Previous = M_Applied.Find(Key);
	if (Previous && not FRTSNetFacetKey::Newer(Version, *Previous))
	{
		return Event.Type == ERTSNetEventType::Death;
	}
	bM_Recheck = true;
	M_Applied.Add(Key, Version);
	return true;
}

void FRTSNetClientObjectStates::RecordApplied(const FRTSNetFacetKey Key, const uint16 Version)
{
	bM_Recheck = true;
	M_Applied.Add(Key, Version);
	// A full record subsumes all older deferred deltas even if their actor vanishes this frame.
	M_Deferred.RemoveAll([Key, Version](const FRTSNetEvent& Event)
	{
		FRTSNetFacetKey DeferredKey;
		uint16 DeferredVersion = 0;
		return FRTSNetFacetKey::FromEvent(Event, DeferredKey, DeferredVersion) && DeferredKey == Key
			&& not FRTSNetFacetKey::Newer(DeferredVersion, Version);
	});
}

bool FRTSNetClientObjectStates::Apply(const ARTSNetStateChannel& Channel, const FPending& Pending)
{
	const auto& Record = Pending.Record;
	const FRTSNetFacetKey Key{Record.Address, Record.Facet};
	FRTSNetEvent Query;
	Query.Address = {Record.Address >> 2, ERTSNetAddressKind(Record.Address & 3)};
	Query.Generation = Record.Generation;
	const auto Target = Channel.ResolveEvent(Query);
	if (PDMerge::Net::IsMergeFacet(Record.Facet))
	{
		return PDMerge::Net::InstallReplication(Channel, Record, Target.Actor, Target.bGone, Channel.ReturnBlocked());
	}
	if (not IsValid(Target.Actor))
	{
		return Target.bGone || (not Target.bExpected && M_Render - Pending.Due > 1.0);
	}
	if (Record.Facet == uint8(ERTSNetFacet::Dead))
	{
		const auto* const Ledger = FRTSNetDeathLedger::Get(Channel.GetWorld());
		if (Ledger && Ledger->Expected.Contains(Record.Address))
		{
			return false;
		}
	}
	const bool bSoldierFacet = Record.Facet == uint8(ERTSNetFacet::SoldierWeapon)
		|| Record.Facet == uint8(ERTSNetFacet::Parachute) || Record.Facet == uint8(ERTSNetFacet::Garrison);
	const TPair<FObjectKey, uint8> Identity(FObjectKey(Target.Actor), Record.Facet);
	const auto* const Previous = bSoldierFacet ? M_SoldierFacets.Find(Identity) : M_Applied.Find(Key);
	if (Previous && not FRTSNetFacetKey::Newer(Record.Version, *Previous))
	{
		return true;
	}
	if (Record.Facet == uint8(ERTSNetFacet::Garrison) && not FRTSGarrison::Apply(*Target.Actor, Record.Body))
	{
		return false;
	}
	if (bSoldierFacet)
	{
		M_SoldierFacets.Add(Identity, Record.Version);
	}
	else
	{
		RecordApplied(Key, Record.Version);
	}
	#if RTS_WITH_MAP_TESTS
	if (Record.Facet == uint8(ERTSNetFacet::Garrison))
	{
		TArray<uint8> Observed;
		if (FRTSGarrison::Observe(*Target.Actor, Observed))
		{
			RTSWindowProof::Report(Record, Observed);
		}
	}
#endif
	if (Record.Facet != uint8(ERTSNetFacet::Garrison))
	{
		FRTSNetFacetHandlers::Apply(ERTSNetFacet(Record.Facet), *Target.Actor, Record.Version, Record.Body);
	}
	return true;
}

void FRTSNetClientObjectStates::Draw(const ARTSNetStateChannel& Channel)
{
	M_Render = Channel.GetClientUnits().GetRenderHostSeconds();
	if (M_Pending.IsEmpty())
	{
		PDMerge::Net::ReconcileReplication(Channel, Channel.ReturnBlocked());
		return;
	}
	const double Now = M_Render;
	TArray<FPending> Work = MoveTemp(M_Pending);
	for (FPending& Pending : Work)
	{
		const bool bWaitingForRender = Pending.Due > Now && not PDMerge::Net::IsMergeFacet(Pending.Record.Facet);
		if (bWaitingForRender || not Apply(Channel, Pending))
		{
			M_Pending.Add(MoveTemp(Pending));
		}
	}
	PDMerge::Net::ReconcileReplication(Channel, Channel.ReturnBlocked());
}
