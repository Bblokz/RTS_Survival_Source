// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Game/Net/State/RTSNetClientWorld.h"
#include "../Start/RTSMatchStart.h"
#include "RTS_Survival/Game/Coop/Contracts/CoopMatchContext.h"

#include "Engine/AssetManager.h"
#include "EngineUtils.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Game/Net/State/RTSNetStateChannel.h"
#include "RTS_Survival/Game/Net/Events/RTSNetMapIds.h"
#include "RTS_Survival/Resources/RadixitePool/RadixitePoolCrystalsComponent.h"
#include "Engine/Level.h"
#include "Engine/StreamableManager.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "UObject/SoftObjectPath.h"
#include "RTS_Survival/Enemy/FreezeStrike/ColdMortar/ColdMortarBattery.h"
#include "RTS_Survival/Game/Net/State/RTSNetHostWorld.h"
#include "RTS_Survival/Game/Net/State/RTSNetMatchBootstrap.h"
#include "RTS_Survival/Game/Net/State/RTSNetWorldRecords.h"
#include "RTS_Survival/Game/Net/State/RTSNetRuntimeActorRecords.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/SupplyPoints/SupplyPoint.h"
#include "RTS_Survival/Weapons/Turret/StandaloneTurret/StandaloneTurret.h"

namespace RTSNetClientWorldPrivate
{
	// Command line of the client: a map actor the host says is gone is hidden and switched off, not destroyed.
	// For telling apart what the removal does from what the end of play of the copy's class does.
	const TCHAR* const RetireSwitch = TEXT("RTSNetRetireRemovedMapActors");

	/** @return The loaded level of that package name, the persistent level for an empty one; null when not loaded. */
	ULevel* FindLevelOfMap(const UWorld& World, const FString& LevelPackage)
	{
		if (LevelPackage.IsEmpty())
		{
			return World.PersistentLevel;
		}
		for (ULevel* const Level : World.GetLevels())
		{
			if (Level != nullptr && UWorld::RemovePIEPrefix(Level->GetOutermost()->GetName()) == LevelPackage)
			{
				return Level;
			}
		}
		return nullptr;
	}

	/** @return The actor of that name in that level only, or null. */
	AActor* FindActorOfLevel(ULevel* Level, const FString& ActorName)
	{
		// Only a name that exists: a name off the network must not grow the name table.
		const FName Name(*ActorName, FNAME_Find);
		if (Level == nullptr || Name.IsNone())
		{
			return nullptr;
		}
		return FindObjectFast<AActor>(Level, Name);
	}

	/**
	 * @brief A standalone turret and a cold mortar battery leave the unit manager's lists only in their death
	 * code, which a removed copy never runs: the same call is made here, and nothing else of that code.
	 */
	void DeregisterAsItsDeathWould(const AActor& Actor)
	{
		const bool bDeregistersOnlyInDeath = Actor.IsA(AStandaloneTurret::StaticClass())
			|| Actor.IsA(AColdMortarBattery::StaticClass());
		if (not bDeregistersOnlyInDeath)
		{
			return;
		}
		const URTSComponent* const RTSComponent = Actor.FindComponentByClass<URTSComponent>();
		// Only one that was added: the call reports an error for one that never was.
		if (IsValid(RTSComponent) && RTSComponent->GetAddToGameState())
		{
			RTSComponent->DeregisterFromGameState();
		}
	}

	void Retire(AActor& Actor)
	{
		Actor.SetActorHiddenInGame(true);
		Actor.SetActorEnableCollision(false);
		Actor.SetActorTickEnabled(false);
	}
}

FRTSNetClientWorld::FRTSNetClientWorld()
{
	bM_RetiresInsteadOfDestroys = FParse::Param(FCommandLine::Get(), RTSNetClientWorldPrivate::RetireSwitch);
	bM_LoadsClassesAhead = URTSNetMatchBootstrap::GetLoadsNetClassesAhead();
}

// Here, where FStreamableHandle is known: the handles are let go with the object.
FRTSNetClientWorld::~FRTSNetClientWorld()
{
	if (M_LevelAddedHandle.IsValid())
	{
		FWorldDelegates::LevelAddedToWorld.Remove(M_LevelAddedHandle);
	}
}

bool FRTSNetClientWorld::ReadMessage(UWorld& World, const uint8* Bytes, const int32 NumBytes, FRTSNetClientObjectStates* Objects,
                                     FRTSNetClientSquads* Squads)
{
	TArray<FRTSNetWorldRecord> Records;
	if (not FRTSNetWorldRecordWire::TryRead(Bytes, NumBytes, Records))
	{
		++M_Stats.MessagesRefused;
		return false;
	}
	++M_Stats.MessagesApplied;
	const auto* const Map = Objects ? FRTSNetMapIds::Get(&World) : nullptr;
	FlushMapRecords(World, Map);
	const bool bWaitForMap = Map && Map->WaitingForVerification();
	for (const FRTSNetWorldRecord& Record : Records)
	{
		if (Record.Kind == ERTSNetWorldRecordKind::ClassInUse)
		{
			LoadClassInUse(Record.Text);
			continue;
		}
		if (Record.Kind == ERTSNetWorldRecordKind::DeathExpected)
		{
			if (not Objects || ((Record.Address & 3) == uint8(ERTSNetAddressKind::Map) && (not Map || Map->bRejected)))
			{
				continue;
			}
			if (Squads && (Record.Address & 3) == uint8(ERTSNetAddressKind::Soldier))
			{
				Squads->ExpectDeath(Record.Address >> 2);
				continue;
			}
			if (auto* const Ledger = FRTSNetDeathLedger::Get(&World))
			{
				Ledger->Expect(Record.Address);
			}
			continue;
		}
		if (Record.Kind == ERTSNetWorldRecordKind::ObjectState)
		{
			if (Objects)
			{
				Objects->Queue(Record);
			}
			continue;
		}
		if (Record.Kind == ERTSNetWorldRecordKind::PoolSlot)
		{
			QueuePoolSlot(Record);
			continue;
		}
		if (Record.Kind == ERTSNetWorldRecordKind::MissionState || Record.Kind == ERTSNetWorldRecordKind::CoopSupplyBay)
		{
			auto* Start = FRTSMatchStart::Find(&World);
			if (not Start || not Start->Coop || not Start->Coop->Apply(Record))
			{
				return false;
			}
			continue;
		}
		if (Record.Kind == ERTSNetWorldRecordKind::RuntimeActor)
		{
			ReadRuntimeActorRecord(World, Record.Body, bWaitForMap);
			continue;
		}
		FRTSNetMapActorKey Key;
		Key.LevelPackage = Record.LevelPackage;
		Key.ActorName = Record.Text;
		if (bWaitForMap)
		{
			M_BeforeMapIds.Add(MoveTemp(Key));
			continue;
		}
		RemoveMapActor(World, Key);
	}
	return true;
}

void FRTSNetClientWorld::FlushMapRecords(UWorld& World, const FRTSNetMapIds* Map)
{
	if (Map && Map->WaitingForVerification())
	{
		return;
	}
	// M1 level/name records remain authoritative even when M2 addresses are unusable.
	const auto Owners = MoveTemp(M_OwnersBeforeMapIds);
	const auto Keys = MoveTemp(M_BeforeMapIds);
	for (const auto& Owner : Owners)
	{
		SetMapActorOwner(World, Owner.Key, Owner.Value);
	}
	for (const auto& Key : Keys)
	{
		RemoveMapActor(World, Key);
	}
}

void FRTSNetClientWorld::Tick(UWorld& World)
{
	if (not M_BeforeMapIds.IsEmpty() || not M_OwnersBeforeMapIds.IsEmpty())
	{
		FlushMapRecords(World, FRTSNetMapIds::Get(&World));
	}
	ApplyPoolSlots(World);
	M_RuntimeActors.Tick(World, World.GetTimeSeconds(), World.GetDeltaSeconds());
}

void FRTSNetClientWorld::QueuePoolSlot(const FRTSNetWorldRecord& Record)
{
	constexpr int32 MaxPendingSlots = 4096;
	for (FRTSNetWorldRecord& Pending : M_PendingPoolSlots)
	{
		if (Pending.Slot.Index == Record.Slot.Index && Pending.Text == Record.Text
			&& Pending.LevelPackage == Record.LevelPackage)
		{
			Pending = Record;
			return;
		}
	}
	if (M_PendingPoolSlots.Num() < MaxPendingSlots)
	{
		M_PendingPoolSlots.Add(Record);
	}
}

void FRTSNetClientWorld::ApplyPoolSlots(UWorld& World)
{
	using namespace RTSNetClientWorldPrivate;
	if (M_PendingPoolSlots.IsEmpty() || not FRTSNetRole::GetIsConnectedClient(&World))
	{
		return;
	}
	TActorIterator<ARTSNetStateChannel> Channel(&World);
	if (not Channel || not Channel->GetHostClock().GetHasSample())
	{
		return;
	}
	const double HostSeconds = Channel->PeekHostTime(FPlatformTime::Seconds());
	for (int32 Index = M_PendingPoolSlots.Num() - 1; Index >= 0; --Index)
	{
		const FRTSNetWorldRecord& Record = M_PendingPoolSlots[Index];
		AActor* const Actor = FindActorOfLevel(FindLevelOfMap(World, Record.LevelPackage), Record.Text);
		auto* const Pool = IsValid(Actor) ? Actor->FindComponentByClass<URadixitePoolCrystalsComponent>() : nullptr;
		if (not IsValid(Pool) || Pool->GetSlotCount() == 0)
		{
			continue;
		}
		const FRTSNetPoolSlot Slot = Record.Slot;
		M_PendingPoolSlots.RemoveAtSwap(Index);
		Pool->ApplyHostSlot(Slot, HostSeconds);
	}
}

void FRTSNetClientWorld::ReadRuntimeActorRecord(UWorld& World, const TArray<uint8>& Body, const bool bWaitForMap)
{
	FRTSNetRuntimeActorRecordData Data;
	if (not FRTSNetRuntimeActorWire::TryReadBody(Body.GetData(), Body.Num(), Data))
	{
		++M_Stats.RuntimeActorRecordsUnreadable;
		return;
	}
	if (Data.Record != ERTSNetRuntimeActorRecord::MapActorOwner)
	{
		M_RuntimeActors.Apply(World, Data, World.GetTimeSeconds());
		return;
	}
	FRTSNetMapActorKey Key;
	Key.LevelPackage = Data.LevelPackage;
	Key.ActorName = Data.Text;
	if (bWaitForMap)
	{
		M_OwnersBeforeMapIds.Emplace(Key, Data.OwningPlayer);
		return;
	}
	SetMapActorOwner(World, Key, Data.OwningPlayer);
}

void FRTSNetClientWorld::SetMapActorOwner(UWorld& World, const FRTSNetMapActorKey& Key, const uint8 OwningPlayer)
{
	using namespace RTSNetClientWorldPrivate;
	// Only a supply point changes hands by this word: its flag, its look and its icon follow its owner. The
	// capture itself (who stands in the circle) is decided on the host; the copy's own capture code is gated.
	ASupplyPoint* const SupplyPoint = Cast<ASupplyPoint>(FindActorOfLevel(FindLevelOfMap(World, Key.LevelPackage), Key.ActorName));
	if (not IsValid(SupplyPoint))
	{
		++M_Stats.MapActorOwnersNotFound;
		return;
	}
	SupplyPoint->ForceCaptureByPlayer(OwningPlayer);
	++M_Stats.MapActorOwnersApplied;
}

void FRTSNetClientWorld::LoadClassInUse(const FString& ClassPath)
{
	if (not bM_LoadsClassesAhead)
	{
		++M_Stats.ClassLoadsSwitchedOff;
		return;
	}
	if (M_ClassHandles.Contains(ClassPath))
	{
		return;
	}
	// A path off the network: only a Blueprint class of the game's own content is asked of the loader.
	if (not FRTSNetWorldRecordWire::GetIsLoadableClassPath(ClassPath))
	{
		++M_Stats.ClassLoadsRefused;
		return;
	}
	if (M_ClassHandles.Num() >= MaxHeldClasses)
	{
		++M_Stats.ClassesOverLimit;
		return;
	}
	Feedback.Learn(ClassPath);
	// In the background: a unit class brings its meshes, materials and animations along. A class that is in
	// memory already gives a finished handle, which keeps it there.
	const TSharedPtr<FStreamableHandle> Handle =
		UAssetManager::GetStreamableManager().RequestAsyncLoad(FSoftObjectPath(ClassPath));
	// Held also when the loader gave none: the path is not asked for again.
	M_ClassHandles.Add(ClassPath, Handle);
	M_Stats.ClassLoadsRequested += Handle.IsValid() ? 1 : 0;
	M_Stats.ClassLoadsRefused += Handle.IsValid() ? 0 : 1;
}

int32 FRTSNetClientWorld::GetNumLoadedClasses() const
{
	int32 NumLoaded = 0;
	for (const TPair<FString, TSharedPtr<FStreamableHandle>>& Pair : M_ClassHandles)
	{
		NumLoaded += Pair.Value.IsValid() && Pair.Value->HasLoadCompleted() ? 1 : 0;
	}
	return NumLoaded;
}

void FRTSNetClientWorld::NoteMapDeath(AActor& Actor)
{
	if (FRTSNetWorldRules::GetIsMapActorWhoseRemovalIsTold(Actor))
	{
		M_MapDeaths.Emplace(FRTSNetWorldRules::MakeMapActorKey(Actor), TWeakObjectPtr<AActor>(&Actor));
	}
}

void FRTSNetClientWorld::RemoveMapActor(UWorld& World, const FRTSNetMapActorKey& Key)
{
	const ERTSNetMapActorLookup Lookup = TryRemoveMapActor(World, Key);
	M_Stats.MapActorsNotFound += Lookup == ERTSNetMapActorLookup::ActorNotFound ? 1 : 0;
	M_Stats.MapActorsLevelNotLoaded += Lookup == ERTSNetMapActorLookup::LevelNotLoaded ? 1 : 0;
	// Only a record whose level is not there waits; one whose level holds no such actor has nothing to wait for.
	if (M_WaitingMapActors.KeepIfLevelMissing(Key, Lookup))
	{
		WatchLevelsOf(World);
	}
	M_Stats.MapActorsWaitingDropped = M_WaitingMapActors.GetNumDropped();
}

ERTSNetMapActorLookup FRTSNetClientWorld::TryRemoveMapActor(UWorld& World, const FRTSNetMapActorKey& Key)
{
	using namespace RTSNetClientWorldPrivate;
	ULevel* const Level = FindLevelOfMap(World, Key.LevelPackage);
	if (Level == nullptr)
	{
		return ERTSNetMapActorLookup::LevelNotLoaded;
	}
	AActor* const Actor = FindActorOfLevel(Level, Key.ActorName);
	const int32 DeathIndex = M_MapDeaths.IndexOfByPredicate([&Key](const auto& Entry)
	{
		return Entry.Key == Key;
	});
	if (DeathIndex != INDEX_NONE)
	{
		const bool bFinished = not M_MapDeaths[DeathIndex].Value.IsValid();
		M_MapDeaths.RemoveAtSwap(DeathIndex);
		if (bFinished && not IsValid(Actor))
		{
			++M_Stats.MapActorsRemoved;
			NoteRemoved(Key);
			return ERTSNetMapActorLookup::Found;
		}
	}
	if (not IsValid(Actor))
	{
		return ERTSNetMapActorLookup::ActorNotFound;
	}
	// The same question the host asked of its actor: a message cannot take anything else out of the map.
	if (not FRTSNetWorldRules::GetIsMapActorWhoseRemovalIsTold(*Actor))
	{
		++M_Stats.MapActorsRefused;
		return ERTSNetMapActorLookup::Found;
	}
	const uint32 MapId = FRTSNetMapIds::Find(*Actor);
	if (MapId && FRTSNetDeathLedger::Hold(*Actor, {MapId, ERTSNetAddressKind::Map}))
	{
		NoteRemoved(Key);
		return ERTSNetMapActorLookup::Found;
	}
	if (bM_RetiresInsteadOfDestroys)
	{
		Retire(*Actor);
		++M_Stats.MapActorsRemoved;
		NoteRemoved(Key);
		return ERTSNetMapActorLookup::Found;
	}
	DeregisterAsItsDeathWould(*Actor);
	bM_IsRemovingMapActor = true;
	const bool bWasDestroyed = Actor->Destroy();
	bM_IsRemovingMapActor = false;
	M_Stats.MapActorsRemoved += bWasDestroyed ? 1 : 0;
	M_Stats.MapActorsNotDestroyed += bWasDestroyed ? 0 : 1;
	if (bWasDestroyed)
	{
		NoteRemoved(Key);
	}
	return ERTSNetMapActorLookup::Found;
}

void FRTSNetClientWorld::NoteRemoved(const FRTSNetMapActorKey& Key)
{
	if (M_RemovedKeys.Num() < MaxRemovedKeysKept)
	{
		M_RemovedKeys.Add(Key);
	}
}

void FRTSNetClientWorld::WatchLevelsOf(UWorld& World)
{
	M_WaitingWorld = &World;
	if (not M_LevelAddedHandle.IsValid())
	{
		M_LevelAddedHandle = FWorldDelegates::LevelAddedToWorld.AddRaw(this, &FRTSNetClientWorld::OnLevelAddedToWorld);
	}
}

void FRTSNetClientWorld::OnLevelAddedToWorld(ULevel* Level, UWorld* World)
{
	// Every world of the process reports here; only the one the records are of is searched.
	if (World == nullptr || M_WaitingWorld.Get() != World)
	{
		return;
	}
	for (int32 Index = M_WaitingMapActors.Num() - 1; Index >= 0; --Index)
	{
		// By value: the entry leaves the list below.
		const FRTSNetMapActorKey Key = M_WaitingMapActors.Get(Index);
		const ERTSNetMapActorLookup Lookup = TryRemoveMapActor(*World, Key);
		if (Lookup == ERTSNetMapActorLookup::LevelNotLoaded)
		{
			continue;
		}
		// Its level is there now: carried out, or this client's copy is gone already. Either way it waits no more.
		M_Stats.MapActorsFoundLater += Lookup == ERTSNetMapActorLookup::Found ? 1 : 0;
		M_Stats.MapActorsNotFound += Lookup == ERTSNetMapActorLookup::ActorNotFound ? 1 : 0;
		M_WaitingMapActors.RemoveAt(Index);
	}
}
