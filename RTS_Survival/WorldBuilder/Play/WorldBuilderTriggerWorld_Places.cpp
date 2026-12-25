// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderTriggerWorld.h"

#include "NavigationSystem.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderOwnedObjects.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderStatementTable.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderTerrain.h"
#include "WorldBuilderMissionSubsystem.h"

// Where an action is that names no point: a random place, a place on a line, or that of a unit.

namespace WorldBuilderTriggerPlacesPrivate
{
	// How often a random place is thrown again when it is inside a house or on a cliff.
	constexpr int32 MaxThrows = 24;
	// How far from the ground that units can walk on a place may be.
	const FVector StandingExtent(150.0, 150.0, 1000.0);

	/** @param Action FWorldBuilderTrigger::GetActionNumber. @return Which list of actions it stands in. */
	FIntPoint GetRun(const int32 Trigger, const int32 Action)
	{
		return FIntPoint(Trigger, FMath::Max(Action, 0) / WorldBuilderTriggerLimits::MaxActions);
	}
}

void FWorldBuilderTriggerWorld::NoteBegin(const int32 Trigger, const EWorldBuilderTriggerPart Part)
{
	M_LastPlaces.Remove(FIntPoint(Trigger, static_cast<int32>(Part)));
}

TOptional<FWorldBuilderStatement> FWorldBuilderTriggerWorld::ResolvePlace(const int32 Trigger, const int32 Action,
                                                                         const FWorldBuilderStatement& Statement)
{
	FWorldBuilderStatement Resolved = Statement;
	if (not WorldBuilderStatements::GetHasPlace(Statement.Kind))
	{
		return Resolved;
	}
	const FIntPoint Run = WorldBuilderTriggerPlacesPrivate::GetRun(Trigger, Action);
	TOptional<FVector2D> Place = ChoosePlace(M_LastPlaces.FindRef(Run), Statement);
	// Also when there is none: "the same place" of the next action is not the one before that.
	if (Statement.Kind != EWorldBuilderStatementKind::UnmarkPlace)
	{
		M_LastPlaces.Add(Run, Place);
	}
	if (Statement.Place.Kind == EWorldBuilderPlaceKind::Point && Place)
	{
		return Resolved;
	}
	if (not Place && Statement.Kind == EWorldBuilderStatementKind::UnmarkPlace)
	{
		// The mark goes away by its trigger, wherever it is.
		Place = FVector2D::ZeroVector;
	}
	if (not Place)
	{
		Report(FString::Printf(TEXT("trigger %d finds no place for an action of kind %d"), Trigger, static_cast<int32>(Statement.Kind)));
		return {};
	}
	Report(FString::Printf(TEXT("trigger %d chose the place %.0f %.0f in way %d"), Trigger, Place->X, Place->Y,
	                       static_cast<int32>(Statement.Place.Kind)));
	M_ChosenPlace = Place.GetValue();
	Resolved.PointKey = ChosenPlaceKey;
	return Resolved;
}

TOptional<FVector2D> FWorldBuilderTriggerWorld::ChoosePlace(const TOptional<FVector2D>& Last, const FWorldBuilderStatement& Statement)
{
	const FWorldBuilderPlace& Place = Statement.Place;
	const TOptional<FVector2D> First = FindPlace(Statement.PointKey);
	const TOptional<FVector2D> Second = FindPlace(Place.SecondKey);
	const FWorldBuilderPoint* const Region = M_Mission.M_Document->Mission.FindRegion(Statement.PointKey);
	switch (Place.Kind)
	{
	case EWorldBuilderPlaceKind::RandomInRegion:
		return Region ? ThrowPlace([this, Region] { return WorldBuilderPlaces::GetRandomIn(*Region, M_PlaceRandom); })
		              : TOptional<FVector2D>();
	case EWorldBuilderPlaceKind::RandomBetween:
		return First && Second
			       ? ThrowPlace([&] { return WorldBuilderPlaces::GetRandomBetween(*First, *Second, M_PlaceRandom); })
			       : TOptional<FVector2D>();
	case EWorldBuilderPlaceKind::ClosestOnLine:
	{
		const TOptional<FVector2D> Near = First && Second ? FindNear(Place) : TOptional<FVector2D>();
		return Near ? WorldBuilderPlaces::GetClosestOnLine(*First, *Second, *Near) : Near;
	}
	case EWorldBuilderPlaceKind::PlacedUnit:
		return FindPlaceOfUnit(Place.UnitKey);
	case EWorldBuilderPlaceKind::FoundUnit:
		return SearchUnit(Place);
	case EWorldBuilderPlaceKind::SameAsBefore:
		return Last;
	default:
		return First;
	}
}

TOptional<FVector2D> FWorldBuilderTriggerWorld::FindLastPlace(const int32 Trigger) const
{
	return M_LastPlaces.FindRef(FIntPoint(Trigger, static_cast<int32>(EWorldBuilderTriggerPart::Main)));
}

TOptional<FVector2D> FWorldBuilderTriggerWorld::FindNear(const FWorldBuilderPlace& Place)
{
	switch (Place.Near)
	{
	case EWorldBuilderNearKind::PlacedUnit: return FindPlaceOfUnit(Place.UnitKey);
	case EWorldBuilderNearKind::FoundUnit: return SearchUnit(Place);
	default: return FindPlace(Place.NearKey);
	}
}

FVector2D FWorldBuilderTriggerWorld::ThrowPlace(const TFunctionRef<FVector2D()> Throw) const
{
	const FVector2D First = Throw();
	FVector2D Place = First;
	for (int32 Index = 1; Index < WorldBuilderTriggerPlacesPrivate::MaxThrows; ++Index)
	{
		if (GetCanStandAt(Place))
		{
			return Place;
		}
		Place = Throw();
	}
	return GetCanStandAt(Place) ? Place : First;
}

bool FWorldBuilderTriggerWorld::GetCanStandAt(const FVector2D& Place) const
{
	const UNavigationSystemV1* const Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(M_Mission.GetWorld());
	if (not IsValid(Navigation) || not IsValid(M_Mission.M_Terrain))
	{
		return true;
	}
	FNavLocation Found;
	const FVector Ground(Place, M_Mission.M_Terrain->GetGroundZ(FVector(Place, 0.0)));
	return Navigation->ProjectPointToNavigation(Ground, Found, WorldBuilderTriggerPlacesPrivate::StandingExtent);
}

TOptional<FVector2D> FWorldBuilderTriggerWorld::FindPlaceOfUnit(const int32 UnitKey) const
{
	if (const FCause* const Cause = M_Causes.Find(UnitKey))
	{
		return Cause->Place;
	}
	for (AActor* const Unit : M_Mission.GetActors(UnitKey))
	{
		if (RTSFunctionLibrary::RTSIsValid(Unit))
		{
			return GetPlaceOf(*Unit);
		}
	}
	// A building that is gone has not moved; where a unit was lost, nobody knows any more.
	const UWorldBuilderCatalog* const Catalog = UWorldBuilderCatalog::Get();
	const FWorldBuilderObject* const Building = M_Mission.M_Document->FindObject(UnitKey);
	const FWorldBuilderCatalogEntry* const Entry = Building && IsValid(Catalog) ? Catalog->FindEntry(Building->CatalogId) : nullptr;
	const bool bStaysThere = Entry && not WorldBuilderOwnedObjects::GetIsUnit(Entry->Category);
	return bStaysThere ? Building->Position : TOptional<FVector2D>();
}

int32 FWorldBuilderTriggerWorld::CountMatching(const int32 PointKey, const FWorldBuilderPlace& Search) const
{
	const FWorldBuilderPoint* const Region = M_Mission.M_Document->Mission.FindRegion(PointKey);
	if (not Region && PointKey != INDEX_NONE)
	{
		return 0;
	}
	int32 Count = 0;
	for (const FWorldBuilderFoundUnit& Unit : ListForSearch(Search))
	{
		Count += WorldBuilderPlaces::GetFits(Search, Region, Unit) ? 1 : 0;
	}
	return Count;
}

TOptional<FVector2D> FWorldBuilderTriggerWorld::SearchUnit(const FWorldBuilderPlace& Search)
{
	const FWorldBuilderPoint* const Region = M_Mission.M_Document->Mission.FindRegion(Search.RegionKey);
	TArray<FWorldBuilderFoundUnit> Units = ListForSearch(Search);
	Units.RemoveAll([&Search, Region](const FWorldBuilderFoundUnit& Unit)
	{
		return not WorldBuilderPlaces::GetFits(Search, Region, Unit);
	});
	const FVector2D Near = FindPlace(Search.NearKey).Get(FVector2D::ZeroVector);
	const int32 Found = WorldBuilderPlaces::Pick(Search, Units, Near, M_PlaceRandom);
	return Units.IsValidIndex(Found) ? Units[Found].Position : TOptional<FVector2D>();
}
