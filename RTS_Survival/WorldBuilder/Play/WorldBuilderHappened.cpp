// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderHappened.h"

#include "RTS_Survival/Game/Players/RTSMatchSlots.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "WorldBuilderStrikeAbilities.h"
#include "WorldBuilderUnitRules.h"

namespace WorldBuilderHappenedPrivate
{
	using EKind = EWorldBuilderStatementKind;
	using ESide = EWorldBuilderTriggerSide;

	constexpr uint8 FirstPlayer = 1;

	/** @param CalledStrike 0 for any, and otherwise one more than an EWorldBuilderStrike. */
	bool GetIsStrike(const uint8 CalledStrike, const EGlobalAbility Ability)
	{
		if (CalledStrike == 0)
		{
			return true;
		}
		constexpr bool bIsSoviet = true;
		const EWorldBuilderStrike Strike = static_cast<EWorldBuilderStrike>(CalledStrike - 1);
		const bool bIsOne = Ability == WorldBuilderStrikeAbilities::Get(Strike, bIsSoviet)
			|| Ability == WorldBuilderStrikeAbilities::Get(Strike, not bIsSoviet);
		return bIsOne && Ability != EGlobalAbility::GA_None;
	}
}

FWorldBuilderHappenedRules::FWorldBuilderHappenedRules(const FWorldBuilderMission& Mission, const UWorldBuilderCatalog* const Catalog,
                                                       const bool bIsCoop, const uint8 EnemyPlayer)
	: M_Mission(Mission)
	, M_Catalog(Catalog)
	, bM_IsCoop(bIsCoop)
	, M_EnemyPlayer(EnemyPlayer)
{
}

TArray<uint8> FWorldBuilderHappenedRules::ListPeople(const EWorldBuilderTriggerSide Side, const bool bIsCoop)
{
	using namespace WorldBuilderHappenedPrivate;
	TArray<uint8> People;
	if (Side == ESide::Players || Side == ESide::FirstPlayer)
	{
		People.Add(FirstPlayer);
	}
	if (bIsCoop && (Side == ESide::Players || Side == ESide::SecondPlayer))
	{
		People.Add(FRTSMatchSlots::Guest);
	}
	return People;
}

TArray<uint8> FWorldBuilderHappenedRules::ListPlayers(const EWorldBuilderTriggerSide Side) const
{
	using namespace WorldBuilderHappenedPrivate;
	const bool bIsEverybody = Side == ESide::Everybody;
	TArray<uint8> Players = ListPeople(bIsEverybody ? ESide::Players : Side, bM_IsCoop);
	if (bIsEverybody || Side == ESide::Enemy)
	{
		Players.Add(M_EnemyPlayer);
	}
	return Players;
}

bool FWorldBuilderHappenedRules::GetFits(const FWorldBuilderSeenUnit& Seen, const FWorldBuilderPlace& Search) const
{
	const FWorldBuilderPoint* const Region = M_Mission.FindRegion(Search.RegionKey);
	const bool bHasRegion = Region || Search.RegionKey == INDEX_NONE;
	if (not bHasRegion || not ListPlayers(Search.Side).Contains(Seen.Player))
	{
		return false;
	}
	const FWorldBuilderUnitEntry* const Wanted = IsValid(M_Catalog) ? M_Catalog->FindUnit(Search.UnitId) : nullptr;
	FWorldBuilderFoundUnit Unit = Seen.Unit;
	Unit.UnitId = Wanted && Wanted->Unit.ToTrainingOption() == Seen.Option ? Wanted->Id : NAME_None;
	return WorldBuilderPlaces::GetFits(Search, Region, Unit);
}

bool FWorldBuilderHappenedRules::GetIsMeant(const FWorldBuilderStatement& Event, const FWorldBuilderHappened& Happened) const
{
	using namespace WorldBuilderHappenedPrivate;
	if (Event.Kind != Happened.Kind)
	{
		return false;
	}
	const bool bIsStage = Event.Stage == Happened.Stage;
	switch (Event.Kind)
	{
	case EKind::AnyLost:
	case EKind::AnyAttacked: return GetFits(Happened.Seen, Event.Place);
	case EKind::AnyEnters:
	case EKind::AnyLeaves: return Event.PointKey == Happened.RegionKey && GetFits(Happened.Seen, Event.Place);
	case EKind::UnitTrained: return bIsStage && GetFits(Happened.Seen, Event.Place);
	default: break;
	}
	if (not ListPlayers(Event.Side).Contains(Happened.Seen.Player))
	{
		return false;
	}
	switch (Event.Kind)
	{
	case EKind::BuildingBuilt: return bIsStage && GetIsBuilt(Event.BuiltKind, Happened);
	case EKind::TechResearched:
		return bIsStage && (Event.Technology == ETechnology::Tech_NONE || Event.Technology == Happened.Technology);
	case EKind::Scavenged: return bIsStage;
	default: return GetIsStrike(Event.CalledStrike, Happened.Ability);
	}
}

bool FWorldBuilderHappenedRules::GetIsBuilt(const EWorldBuilderBuiltKind Kind, const FWorldBuilderHappened& Happened)
{
	const FTrainingOption& Option = Happened.Seen.Option;
	const bool bIsOfBase = Option.UnitType == EAllUnitType::UNType_Nomadic;
	switch (Kind)
	{
	case EWorldBuilderBuiltKind::Any: return true;
	case EWorldBuilderBuiltKind::BaseBuilding: return bIsOfBase;
	case EWorldBuilderBuiltKind::Expansion: return not bIsOfBase && not Happened.bIsFieldDefense;
	case EWorldBuilderBuiltKind::FieldDefense: return Happened.bIsFieldDefense;
	default: break;
	}
	const int32 Building = static_cast<int32>(Kind) - static_cast<int32>(EWorldBuilderBuiltKind::FirstBuilding);
	const ENomadicSubtype Wanted = WorldBuilderUnitRules::GetGameBuilding(static_cast<EWorldBuilderBuilding>(Building));
	return bIsOfBase && Option.SubtypeValue == static_cast<uint8>(Wanted);
}

void FWorldBuilderRegionWatch::Replace(const FObjectKey& Old, const FObjectKey& New)
{
	for (TPair<int32, TSet<FObjectKey>>& Region : M_Inside)
	{
		if (Region.Value.Remove(Old) > 0)
		{
			Region.Value.Add(New);
		}
	}
}

TArray<FWorldBuilderRegionWatch::FCrossing> FWorldBuilderRegionWatch::Look(const FWorldBuilderMission& Mission,
                                                                          const TArray<TPair<FObjectKey, FVector2D>>& Units)
{
	TArray<FCrossing> Crossings;
	for (TPair<int32, TSet<FObjectKey>>& Region : M_Inside)
	{
		const FWorldBuilderPoint* const Shape = Mission.FindRegion(Region.Key);
		TSet<FObjectKey> Now;
		for (const TPair<FObjectKey, FVector2D>& Unit : Units)
		{
			if (Shape && Shape->GetContains(Unit.Value))
			{
				Now.Add(Unit.Key);
			}
		}
		for (const FObjectKey& Unit : Now.Difference(Region.Value))
		{
			Crossings.Add({Unit, Region.Key, true});
		}
		for (const FObjectKey& Unit : Region.Value.Difference(Now))
		{
			Crossings.Add({Unit, Region.Key, false});
		}
		Region.Value = MoveTemp(Now);
	}
	if (not bM_HasLooked)
	{
		Crossings.Reset();
	}
	bM_HasLooked = true;
	return Crossings;
}
