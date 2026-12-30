#include "RTS_Survival/Game/Coop/Contracts/CoopMatchContext.h"
#include "RTSResumeStream.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Net/PDMergeReplication.h"
#include "RTSFacetReadback.h"
#include "RTSResumeSession.h"
#include "../Start/RTSMatchStart.h"
#include "../Orders/RTSOrderSession.h"
#include "../State/RTSNetStateChannel.h"
#include "../Events/RTSNetMapIds.h"
#include "../../Players/RTSPlayerStatesSubsystem.h"
#include "Engine/World.h"
#include "Engine/Level.h"
#include "RTS_Survival/Resources/RadixitePool/RadixitePoolCrystalsComponent.h"
#include "RTS_Survival/Resources/Resource.h"
#include "RTS_Survival/Resources/ResourceComponent/ResourceComponent.h"
#include "RTS_Survival/SupplyPoints/SupplyPoint.h"

namespace RTSResumeReplica
{
	constexpr uint64 SoldierBit = uint64(1) << 63;
	AActor* MapActor(UWorld& World, const FString& Package, const FString& Name)
	{
		const FName Existing(*Name, FNAME_Find);
		if (Existing.IsNone())
		{
			return nullptr;
		}
		for (ULevel* Level : World.GetLevels())
		{
			if (Level && (Package.IsEmpty() ? Level == World.PersistentLevel
				: UWorld::RemovePIEPrefix(Level->GetOutermost()->GetName()) == Package))
			{
				return FindObjectFast<AActor>(Level, Existing);
			}
		}
		return nullptr;
	}

	uint64 ActorKey(const uint64 Address)
	{
		const auto Kind = ERTSNetAddressKind(Address & 3);
		if (Kind == ERTSNetAddressKind::Pawn)
		{
			return Address >> 2;
		}
		return Kind == ERTSNetAddressKind::Soldier ? SoldierBit | (Address >> 2) : 0;
	}
}

bool FRTSResumeStream::Start(const ERTSSnapshotSection Section, const bool bReplacement)
{
	if (not bReplacement)
	{
		State.InstalledRoster.Reset();
		State.InstalledWorld.Reset();
	}
	State.Section = Section;
	State.Cursor = 0;
	State.Order.Reset();
	State.Rosters.Reset();
	State.Records.Reset();
	State.Keys.Reset();
	State.Parents.Parents.Reset();
	State.Velocities.Reset();
	if (Section == ERTSSnapshotSection::Identity)
	{
		State.Actors.Reset();
	}
	return Providers.Start(Section, bReplacement);
}

bool FRTSResumeStream::Apply(const FRTSResumeRow& Row)
{
	using ESection = ERTSSnapshotSection;
	if (State.Section == ESection::Identity && Row.Kind == RTSResumeRows::Slots)
	{
		TArray<uint8> Local;
		return not Row.Key && Observe(Row.Kind, Row.Key, Local) && Local == Row.Data;
	}
	if (State.Section == ESection::Identity && Row.Kind == RTSResumeRows::Pawn)
	{
		State.Keys.Add(Row.Key);
		return Row.Key > 1 && Row.Key < RTSResumeReplica::SoldierBit;
	}
	if (State.Section == ESection::World && Row.Kind == RTSResumeRows::Roster)
	{
		auto& Records = State.Rosters.Add(Row.Key);
		if (not FRTSNetRosterWire::TryRead(Row.Data.GetData(), Row.Data.Num(), Records)
			|| (not State.InstalledRoster.Contains(Row.Key)
				&& not Stream.M_ClientSquads.ReadRosterMessage(Row.Data.GetData(), Row.Data.Num())))
		{
			return false;
		}
		State.InstalledRoster.Add(Row.Key);
		return true;
	}
	if ((State.Section == ESection::World && Row.Kind == RTSResumeRows::World)
		|| (State.Section == ESection::Results && Row.Kind == RTSResumeRows::Result))
	{
		return ApplyWorld(Row);
	}
	if (State.Section == ESection::Private && Row.Kind == RTSResumeRows::Mission)
	{
		if (Row.Key == RTSResumeRows::ObjectiveKey)
		{
			return State.Mission.ApplyRecord(Row.Data);
		}
		auto* Start = FRTSMatchStart::Find(&World);
		return Row.Key == RTSResumeRows::CoopKey && Start && Start->Coop && Start->Coop->Restore(Row.Data);
	}
	if (State.Section == ESection::Poses && Row.Kind == RTSResumeRows::Pose)
	{
		return ApplyPose(Row);
	}
	if (State.Section == ESection::Units && Row.Kind <= RTSResumeRows::Flight)
	{
		return ApplyUnit(Row);
	}
	return Providers.Apply(Row);
}

bool FRTSResumeStream::ApplyWorld(const FRTSResumeRow& Row)
{
	auto& Records = State.Records.Add(Row.Key);
	if (not FRTSNetWorldRecordWire::TryRead(Row.Data.GetData(), Row.Data.Num(), Records))
	{
		return false;
	}
	for (const auto& Entry : Records)
	{
		if (Entry.Kind == ERTSNetWorldRecordKind::DeathExpected)
		{
			return false;
		}
	}
	if (not State.InstalledWorld.Contains(Row.Key)
		&& not Stream.M_ClientWorld.ReadMessage(World, Row.Data.GetData(), Row.Data.Num(),
			&Stream.M_ClientObjects, &Stream.M_ClientSquads))
	{
		return false;
	}
	State.InstalledWorld.Add(Row.Key);
	return true;
}

bool FRTSResumeStream::ReadyWorld()
{
	auto& Client = Stream.M_ClientWorld;
	// Attached buildings look for the headquarters of their player, so owners have to be known before they apply.
	const auto* const Match = FRTSMatchStart::Find(&World);
	if (Match && Match->Orders)
	{
		Match->Orders->Resolver.ApplyPawnOwners(Stream);
	}
	auto Pending = MoveTemp(Client.M_PendingPoolSlots);
	for (const auto& Entry : Pending)
	{
		auto* const Actor = RTSResumeReplica::MapActor(World, Entry.LevelPackage, Entry.Text);
		auto* const Pool = IsValid(Actor) ? Actor->FindComponentByClass<URadixitePoolCrystalsComponent>() : nullptr;
		if (not IsValid(Pool) || Entry.Slot.Index < 0 || Pool->GetSlotCount() <= Entry.Slot.Index)
		{
			Client.M_PendingPoolSlots.Add(Entry);
			continue;
		}
		Pool->ApplyHostSlot(Entry.Slot, State.Stamp);
	}
	Client.Tick(World);
	// Break grace is measured on the live render clock. No delta can precede this baseline.
	auto& Objects = Stream.M_ClientObjects;
	auto Facets = MoveTemp(Objects.M_Pending);
	for (auto& Facet : Facets)
	{
		if (not Objects.Apply(Stream, Facet))
		{
			Objects.M_Pending.Add(MoveTemp(Facet));
		}
	}
	PDMerge::Net::ReconcileReplication(Stream, true);
	const auto& Stats = Client.GetStats();
	if (Client.GetNumWaitingMapActors() || Client.M_PendingPoolSlots.Num() || Stream.M_ClientObjects.Waiting()
		|| Client.GetNumLoadedClasses() != Client.GetNumHeldClasses() || Stats.RuntimeActorRecordsUnreadable
		|| Stats.MapActorsWaitingDropped || Stats.MapActorOwnersNotFound)
	{
		return false;
	}
	for (const auto& Pair : Client.M_RuntimeActors.M_Copies)
	{
		const auto& Copy = Pair.Value;
		if (not Copy.Actor.Get() || Copy.bHasStateToShow || Copy.bWasGivenUp)
		{
#if RTS_WITH_MAP_TESTS
			if (State.WaitingCopy != Pair.Key)
			{
				State.WaitingCopy = Pair.Key;
				UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE LIVE waiting copy=%u actor=%s state=%d given_up=%d"),
					uint32(Pair.Key), *GetNameSafe(Copy.Actor.Get()), int32(Copy.bHasStateToShow), int32(Copy.bWasGivenUp));
			}
#endif
			return false;
		}
	}
	return true;
}

ERTSApplyResult FRTSResumeStream::Resolve()
{
	using ESection = ERTSSnapshotSection;
	using EResult = ERTSApplyResult;
	if (State.Section == ESection::Identity)
	{
		while (State.Keys.IsValidIndex(State.Cursor))
		{
			if (not BindPawn(State.Keys[State.Cursor]))
			{
				return EResult::Waiting;
			}
			++State.Cursor;
		}
	}
	if (State.Section == ESection::World && not BuildSoldiers())
	{
		return EResult::Waiting;
	}
	if ((State.Section == ESection::World || State.Section == ESection::Results) && not ReadyWorld())
	{
		return EResult::Waiting;
	}
	if (State.Section != ESection::Poses)
	{
		const auto Result = Providers.Resolve();
#if RTS_WITH_MAP_TESTS
		if (State.Section == ESection::World && Result == EResult::Applied)
		{
			const int32 Soldiers = Stream.M_ClientSquads.GetTable().Num();
			UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE LIVE replica pawns=%d soldiers=%d runtime=%d generation=%u"),
				State.Actors.Num() - Soldiers, Soldiers, Stream.M_ClientWorld.M_RuntimeActors.M_Copies.Num(),
				Stream.M_ClientSquads.GetRosterGeneration());
		}
#endif
		return Result;
	}
	#if RTS_WITH_MAP_TESTS
	const auto* const Context = FRTSMatchStart::Find(&World);
	auto* const Drive = Context && Context->Resume ? Context->Resume->Smoke.Get() : nullptr;
	if (Drive && Drive->Case == TEXT("ResumeRepair") && not Drive->bUnresolved && not State.Actors.IsEmpty())
	{
		Drive->bUnresolved = true;
		// Invalidate one pending dependency. The replacement rebuilds the parent map from scratch.
		State.Parents.Parents.Remove(State.Actors.CreateConstIterator().Key());
	}
#endif
	FRTSResumeParents Dependencies;
	for (const auto& Pair : State.Parents.Parents)
	{
		Dependencies.Parents.Add(Pair.Key, RTSResumeReplica::ActorKey(Pair.Value));
	}
	if (Dependencies.Parents.Num() != State.Actors.Num() || not Dependencies.Sort(State.Order))
	{
		return EResult::Invalid;
	}
	for (const uint64 Key : State.Order)
	{
		if (not Attach(Key))
		{
			return EResult::Waiting;
		}
	}
	return Providers.Resolve();
}

bool FRTSResumeStream::Attach(const uint64 Key)
{
	auto* const Actor = State.Actors.FindRef(Key).Get();
	if (not Actor)
	{
		return false;
	}
	const uint64 Address = State.Parents.Parents.FindRef(Key);
	if (not Address)
	{
		Actor->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
		return true;
	}
	auto* Parent = State.Actors.FindRef(RTSResumeReplica::ActorKey(Address)).Get();
	bool bGone = false, bExpected = false;
	if (ERTSNetAddressKind(Address & 3) == ERTSNetAddressKind::Runtime)
	{
		Parent = Stream.M_ClientWorld.GetRuntimeActors().FindEventTarget(uint32(Address >> 2), bGone, bExpected);
	}
	if (ERTSNetAddressKind(Address & 3) == ERTSNetAddressKind::Map)
	{
		Parent = FRTSNetMapIds::Resolve(World, uint32(Address >> 2));
	}
	return IsValid(Parent) && (Actor->GetAttachParentActor() == Parent
		|| Actor->AttachToActor(Parent, FAttachmentTransformRules::KeepWorldTransform));
}

bool FRTSResumeStream::Observe(const uint8 Kind, const uint64 Key, TArray<uint8>& Canonical) const
{
	using ESection = ERTSSnapshotSection;
	if (State.Section == ESection::Identity && (Kind == RTSResumeRows::Slots || Kind == RTSResumeRows::Pawn))
	{
		const auto* const Slots = URTSPlayerStatesSubsystem::Match(&World);
		const auto* const Actor = State.Actors.FindRef(Key).Get();
		if (not Slots || (Key && not Actor))
		{
			return false;
		}
		FRTSStartWire Body;
		Body.PutText(Key ? Actor->GetClass()->GetPathName() : Slots->Digest());
		Canonical = MoveTemp(Body.Data);
		return true;
	}
	if (State.Section == ESection::World && Kind == RTSResumeRows::Roster)
	{
		return ObserveRoster(Key, Canonical);
	}
	if ((State.Section == ESection::World && Kind == RTSResumeRows::World)
		|| (State.Section == ESection::Results && Kind == RTSResumeRows::Result))
	{
		return ObserveWorld(Key, Canonical);
	}
	if (State.Section == ESection::Private && Kind == RTSResumeRows::Mission)
	{
		auto* Start = FRTSMatchStart::Find(&World);
		if (Key == RTSResumeRows::ObjectiveKey)
		{
			Canonical = State.Mission.WorldRecord();
			return not Canonical.IsEmpty();
		}
		if (Key != RTSResumeRows::CoopKey || not Start || not Start->Coop)
		{
			return false;
		}
		Canonical = Start->Coop->Snapshot();
		return not Canonical.IsEmpty();
	}
	if (State.Section == ESection::Poses && Kind == RTSResumeRows::Pose)
	{
		return ObservePose(Key, Canonical);
	}
	if (State.Section == ESection::Units && Kind <= RTSResumeRows::Flight)
	{
		return ObserveUnit(Key, Canonical);
	}
	return Providers.Observe(Kind, Key, Canonical);
}

bool FRTSResumeStream::ObserveRoster(const uint64 Key, TArray<uint8>& Data) const
{
	using EKind = ERTSNetRosterRecordKind;
	using FWire = FRTSNetRosterWire;
	const auto* const Records = State.Rosters.Find(Key);
	if (not Records)
	{
		return false;
	}
	const auto& Roster = Stream.M_ClientSquads.GetRoster();
	FWire::Begin(Data);
	for (const auto& Entry : *Records)
	{
		const auto* const Squad = Roster.FindSquad(Entry.Squad.SquadId);
		const auto* const Path = Roster.FindClassPath(Entry.ClassIndex);
		if (Entry.Kind == EKind::Squad && Squad && FWire::TryAppendSquad(Data, *Squad))
		{
			continue;
		}
		if (Entry.Kind == EKind::ClassDefined && Path && FWire::TryAppendClass(Data, Entry.ClassIndex, *Path))
		{
			continue;
		}
		if (Entry.Kind == EKind::Reset && FWire::TryAppendReset(Data, Roster.GetLastResetGeneration()))
		{
			continue;
		}
		if (Entry.Kind == EKind::MapSquadRemoved && not IsValid(RTSResumeReplica::MapActor(World, {}, Entry.MapName))
			&& FWire::TryAppendMapSquadRemoved(Data, Entry.MapName))
		{
			continue;
		}
		return false;
	}
	return true;
}

bool FRTSResumeStream::ObserveRuntime(TArray<uint8>& Body) const
{
	using FWire = FRTSNetRuntimeActorWire;
	using ERecord = ERTSNetRuntimeActorRecord;
	FRTSNetRuntimeActorRecordData Entry;
	if (not FWire::TryReadBody(Body.GetData(), Body.Num(), Entry))
	{
		return false;
	}
	const auto& Runtime = Stream.M_ClientWorld.M_RuntimeActors;
	if (Entry.Record == ERecord::Class)
	{
		return FWire::MakeClassBody(Entry.ClassNumber, Runtime.M_Paths.FindRef(Entry.ClassNumber), Body);
	}
	if (Entry.Record == ERecord::MapActorOwner)
	{
		const auto* const Point = Cast<ASupplyPoint>(RTSResumeReplica::MapActor(World, Entry.LevelPackage, Entry.Text));
		return IsValid(Point) && FWire::MakeMapActorOwnerBody(Entry.LevelPackage, Entry.Text, Point->GetOwningPlayer(), Body);
	}
	const auto* const Copy = Runtime.M_Copies.Find(Entry.ActorId);
	if (not Copy || not Copy->Actor.Get() || Entry.Record != ERecord::Spawned)
	{
		return false;
	}
	FWire::MakeSpawnedBody(Entry.ActorId, Copy->Kind, Copy->ClassNumber, Copy->State, Body);
	return true;
}

bool FRTSResumeStream::ObserveRecord(FRTSNetWorldRecord& Record) const
{
	using EKind = ERTSNetWorldRecordKind;
	const auto& Client = Stream.M_ClientWorld;
	if (Record.Kind == EKind::ClassInUse)
	{
		return Client.M_ClassHandles.Contains(Record.Text) && Client.GetNumHeldClasses() == Client.GetNumLoadedClasses();
	}
	if (Record.Kind == EKind::RuntimeActor)
	{
		return ObserveRuntime(Record.Body);
	}
	if (Record.Kind == EKind::ObjectState)
	{
		if (PDMerge::Net::IsMergeFacet(Record.Facet))
		{
			return PDMerge::Net::ReadInstalledMergeFacet(Stream, Record);
		}
		const auto& Objects = Stream.M_ClientObjects;
		const FRTSNetFacetKey Key{Record.Address, Record.Facet};
		const auto* Version = Objects.M_Applied.Find(Key);
		if (Record.Facet == uint8(ERTSNetFacet::SoldierWeapon) || Record.Facet == uint8(ERTSNetFacet::Parachute)
			|| Record.Facet == uint8(ERTSNetFacet::Garrison))
		{
			const auto* const Actor = State.Actors.FindRef(RTSResumeReplica::ActorKey(Record.Address)).Get();
			Version = Actor ? Objects.M_SoldierFacets.Find(TPair<FObjectKey, uint8>(FObjectKey(Actor), Record.Facet)) : nullptr;
		}
		FRTSNetEvent Query;
		Query.Address = {Record.Address >> 2, ERTSNetAddressKind(Record.Address & 3)};
		Query.Generation = Record.Generation;
		auto* const Installed = Stream.ResolveEvent(Query).Actor;
		return Version && *Version == Record.Version && IsValid(Installed)
			&& FRTSFacetReadback::Read(*Installed, ERTSNetFacet(Record.Facet), Record.Body);
	}
	auto* const Actor = RTSResumeReplica::MapActor(World, Record.LevelPackage, Record.Text);
	if (Record.Kind == EKind::MapActorRemoved)
	{
		return not IsValid(Actor);
	}
	const auto* const Pool = IsValid(Actor) ? Actor->FindComponentByClass<URadixitePoolCrystalsComponent>() : nullptr;
	if (Record.Kind != EKind::PoolSlot || not IsValid(Pool) || Record.Slot.Index < 0 || Record.Slot.Index >= Pool->GetSlotCount())
	{
		return false;
	}
	auto& Slot = Record.Slot;
	Slot.Generation = Pool->GetRegrowthCount(Slot.Index);
	const auto* const Crystal = Pool->GetCrystalInSlot(Slot.Index);
	const auto* const Resource = IsValid(Crystal) ? Crystal->GetResourceComponent() : nullptr;
	Slot.Amount = IsValid(Resource) ? Resource->GetTotalAmount() : FRTSNetPoolSlot::Destroyed;
	return true;
}

bool FRTSResumeStream::ObserveWorld(const uint64 Key, TArray<uint8>& Data) const
{
	const auto* const Records = State.Records.Find(Key);
	if (not Records)
	{
		return false;
	}
	FRTSNetHostWorldRecords Observed;
	for (auto Entry : *Records)
	{
		if (not ObserveRecord(Entry))
		{
			return false;
		}
		Observed.M_Records.Add(MoveTemp(Entry));
	}
	return Observed.BuildMessage(Data) && not Observed.GetHasUnsent();
}
