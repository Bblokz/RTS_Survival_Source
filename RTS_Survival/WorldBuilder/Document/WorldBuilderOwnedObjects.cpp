// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderOwnedObjects.h"

#include "Algo/StableSort.h"
#include "RTS_Survival/Game/Players/RTSMatchSlots.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Skirmish/SkirmishSetupTypes.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "WorldBuilderDocument.h"

namespace WorldBuilderOwnedObjectsPrivate
{
	constexpr int32 HumanPlayer = 1;

	/** In co-op the seats are fixed: the host, the guest and the enemy of both. */
	int32 GetCoopPlayer(const EWorldBuilderOwner Owner)
	{
		switch (Owner)
		{
		case EWorldBuilderOwner::Player1: return FRTSMatchSlots::Host;
		case EWorldBuilderOwner::Player2: return FRTSMatchSlots::Guest;
		case EWorldBuilderOwner::Enemy: return FRTSMatchSlots::Soviet;
		default: return INDEX_NONE;
		}
	}

	/** A match without a target of an objective could not be won. A skirmish keeps its objectives, but does not use them. */
	TArray<int32> ListTargetsFirst(const FWorldBuilderDocument& Document)
	{
		TSet<int32> Targets;
		const bool bHasObjectives = Document.Header.Type != EWorldBuilderMapType::Skirmish;
		for (int32 Index = 0; bHasObjectives && Index < Document.Mission.Objectives.Num(); ++Index)
		{
			Targets.Append(Document.Mission.Objectives[Index].Targets);
		}
		TArray<int32> Indices;
		Indices.Reserve(Document.Objects.Num());
		for (int32 Index = 0; Index < Document.Objects.Num(); ++Index)
		{
			Indices.Add(Index);
		}
		Algo::StableSortBy(Indices, [&](const int32 Index) { return Targets.Contains(Document.Objects[Index].Key) ? 0 : 1; });
		return Indices;
	}

	int32 GetMissionPlayer(const EWorldBuilderOwner Owner)
	{
		switch (Owner)
		{
		case EWorldBuilderOwner::Player1: return HumanPlayer;
		case EWorldBuilderOwner::Enemy: return RTSPlayers::FirstAIPlayer;
		default: return INDEX_NONE;
		}
	}

	const FWorldBuilderCatalogEntry* FindTarget(const FWorldBuilderDocument& Document, const UWorldBuilderCatalog& Catalog,
	                                            const int32 Key)
	{
		const FWorldBuilderObject* const Object = Document.FindObject(Key);
		const FWorldBuilderCatalogEntry* const Entry = Object ? Catalog.FindEntry(Object->CatalogId) : nullptr;
		return Entry && Entry->GetCanBeTarget() ? Entry : nullptr;
	}
}

bool WorldBuilderOwnedObjects::GetIsUnit(const EWorldBuilderCategory Category)
{
	switch (Category)
	{
	case EWorldBuilderCategory::Tanks:
	case EWorldBuilderCategory::Vehicles:
	case EWorldBuilderCategory::Infantry:
	case EWorldBuilderCategory::TeamWeapons:
	case EWorldBuilderCategory::Aircraft:
		return true;
	default:
		return false;
	}
}

EWorldBuilderOwner WorldBuilderOwnedObjects::GetOwner(const FWorldBuilderDocument& Document,
                                                      const UWorldBuilderCatalog& Catalog, const FWorldBuilderObject& Object)
{
	const FWorldBuilderCatalogEntry* const Entry = Catalog.FindEntry(Object.CatalogId);
	if (not Entry || not Entry->GetHasOwner())
	{
		return EWorldBuilderOwner::None;
	}
	return WorldBuilderOwners::Fit(Object.Owner, Document.Header.Type);
}

EWorldBuilderOwner WorldBuilderOwnedObjects::GetOwner(const FWorldBuilderDocument& Document, const FWorldBuilderGroup& Group)
{
	const bool bIsOfSecond = Group.bForSecondPlayer && Document.Header.Type == EWorldBuilderMapType::Coop;
	const EWorldBuilderOwner Player = bIsOfSecond ? EWorldBuilderOwner::Player2 : EWorldBuilderOwner::Player1;
	return Group.GetIsOwn() ? Player : EWorldBuilderOwner::Enemy;
}

int32 WorldBuilderOwnedObjects::GetPlayer(const EWorldBuilderOwner Owner, const EWorldBuilderMapType Type,
                                          const TConstArrayView<FSkirmishResolvedPlayer> Players)
{
	using namespace WorldBuilderOwnedObjectsPrivate;
	switch (Type)
	{
	case EWorldBuilderMapType::Mission: return GetMissionPlayer(Owner);
	case EWorldBuilderMapType::Coop: return GetCoopPlayer(Owner);
	default: break;
	}
	const int32 Start = WorldBuilderOwners::GetStart(Owner);
	const FSkirmishResolvedPlayer* const Player = Players.FindByPredicate([Start](const FSkirmishResolvedPlayer& Each)
	{
		return Start != INDEX_NONE && Each.StartPosition == Start;
	});
	return Player ? Player->Player : INDEX_NONE;
}

bool WorldBuilderOwnedObjects::GetCanBeTarget(const FWorldBuilderDocument& Document, const UWorldBuilderCatalog& Catalog,
                                              const int32 Key)
{
	return WorldBuilderOwnedObjectsPrivate::FindTarget(Document, Catalog, Key) != nullptr;
}

bool WorldBuilderOwnedObjects::GetTakesOrders(const FWorldBuilderDocument& Document, const UWorldBuilderCatalog& Catalog,
                                              const int32 Key)
{
	const FWorldBuilderCatalogEntry* const Entry = WorldBuilderOwnedObjectsPrivate::FindTarget(Document, Catalog, Key);
	return Entry && GetIsUnit(Entry->Category);
}

bool WorldBuilderOwnedObjects::GetFitsObjective(const FWorldBuilderDocument& Document, const UWorldBuilderCatalog& Catalog,
                                                const int32 Key, const EWorldBuilderObjectiveKind Kind)
{
	if (not GetCanBeTarget(Document, Catalog, Key))
	{
		return false;
	}
	const EWorldBuilderOwner Owner = GetOwner(Document, Catalog, *Document.FindObject(Key));
	return Kind == EWorldBuilderObjectiveKind::Protect ? WorldBuilderOwners::GetIsPlayer(Owner)
	                                                   : Owner == EWorldBuilderOwner::Enemy;
}

bool WorldBuilderOwnedObjects::GetCanAppear(const FWorldBuilderDocument& Document, const UWorldBuilderCatalog& Catalog,
                                            const FWorldBuilderObject& Object)
{
	const EWorldBuilderOwner Owner = GetOwner(Document, Catalog, Object);
	const int32 Start = Document.Header.Type == EWorldBuilderMapType::Skirmish ? WorldBuilderOwners::GetStart(Owner) : INDEX_NONE;
	return Start == INDEX_NONE || Document.Header.Starts.IsValidIndex(Start);
}

TBitArray<> WorldBuilderOwnedObjects::FindAppearing(const FWorldBuilderDocument& Document, const UWorldBuilderCatalog& Catalog)
{
	TBitArray<> Appearing(false, Document.Objects.Num());
	TMap<EWorldBuilderOwner, int32> LeftOut;
	for (const int32 Index : ListForMatch(Document, Catalog, LeftOut))
	{
		Appearing[Index] = GetCanAppear(Document, Catalog, Document.Objects[Index]);
	}
	for (int32 Index = 0; Index < Document.Objects.Num(); ++Index)
	{
		// Scenery is always there.
		Appearing[Index] = Appearing[Index] || GetOwner(Document, Catalog, Document.Objects[Index]) == EWorldBuilderOwner::None;
	}
	return Appearing;
}

TArray<int32> WorldBuilderOwnedObjects::ListForMatch(const FWorldBuilderDocument& Document,
                                                     const UWorldBuilderCatalog& Catalog,
                                                     TMap<EWorldBuilderOwner, int32>& OutLeftOut)
{
	TArray<int32> Buildings;
	TArray<int32> Units;
	TMap<EWorldBuilderOwner, int32> BuildingCounts;
	TMap<EWorldBuilderOwner, int32> UnitCounts;
	for (const int32 Index : WorldBuilderOwnedObjectsPrivate::ListTargetsFirst(Document))
	{
		const FWorldBuilderObject& Object = Document.Objects[Index];
		const EWorldBuilderOwner Owner = GetOwner(Document, Catalog, Object);
		if (Owner == EWorldBuilderOwner::None)
		{
			continue;
		}
		const bool bIsUnit = GetIsUnit(Catalog.FindEntry(Object.CatalogId)->Category);
		int32& Count = (bIsUnit ? UnitCounts : BuildingCounts).FindOrAdd(Owner);
		if (Count >= (bIsUnit ? MaxUnits : MaxBuildings))
		{
			++OutLeftOut.FindOrAdd(Owner);
			continue;
		}
		++Count;
		(bIsUnit ? Units : Buildings).Add(Index);
	}
	// Back in the order of the map.
	Buildings.Sort();
	Units.Sort();
	Buildings.Append(Units);
	return Buildings;
}
