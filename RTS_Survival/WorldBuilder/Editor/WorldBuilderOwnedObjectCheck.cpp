// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderOwnedObjectCheck.h"

#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderOwnedObjects.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderTerrain.h"
#include "WorldBuilderValidation.h"

#define LOCTEXT_NAMESPACE "WorldBuilderOwnedObjectCheck"

namespace WorldBuilderOwnedObjectCheckPrivate
{
	// Under the 44 degrees of the project's navmesh; on steeper ground a unit cannot leave its place.
	constexpr float MaxUnitSlope = 42.f;
	// Buildings are flat underneath, so one side already hangs in the air here.
	constexpr float MaxBuildingSlope = 12.f;
	// A unit that is raised or sunk further than this falls down, or falls through the ground.
	constexpr float MaxUnitLiftCm = 150.f;
	// The trucks and tanks that a player begins with come down here.
	constexpr double ArrivalRadiusCm = 1000.0;

	/** One problem, however many objects have it. */
	struct FFound
	{
		int32 Count = 0;
		FVector2D First = FVector2D::ZeroVector;

		void Add(const FVector2D& Position)
		{
			First = Count == 0 ? Position : First;
			++Count;
		}
	};

	struct FAllFound
	{
		FFound InTheAir;
		FFound SteepUnits;
		FFound SteepBuildings;
		FFound InArrivalPlace;
		FFound OtherOwner;
		TMap<EWorldBuilderOwner, FFound> WithoutStart;
	};

	float GetSlope(const UWorldBuilderTerrain& Terrain, const FVector2D& Position)
	{
		const FVector2D Vertex = Terrain.WorldToVertex(FVector(Position, 0.0));
		return Terrain.GetData().GetSlopeDegrees(FMath::RoundToInt32(Vertex.X), FMath::RoundToInt32(Vertex.Y),
		                                         Terrain.GetQuadSizeCm());
	}

	/** Barriers and trenches follow the ground, so only things with a floor count. */
	bool GetNeedsFlatGround(const EWorldBuilderCategory Category)
	{
		return Category == EWorldBuilderCategory::EnemyBuildings || Category == EWorldBuilderCategory::Expansions
			|| Category == EWorldBuilderCategory::WeaponPits;
	}

	void CheckOwner(const FWorldBuilderDocument& Document, const FWorldBuilderObject& Object, const EWorldBuilderOwner Owner,
	                FAllFound& Found)
	{
		if (Object.Owner != Owner && Object.Owner != EWorldBuilderOwner::None)
		{
			Found.OtherOwner.Add(Object.Position);
		}
		const bool bIsSkirmish = Document.Header.Type == EWorldBuilderMapType::Skirmish;
		if (bIsSkirmish && not Document.Header.Starts.IsValidIndex(WorldBuilderOwners::GetStart(Owner)))
		{
			Found.WithoutStart.FindOrAdd(Owner).Add(Object.Position);
		}
	}

	void CheckPlace(const FWorldBuilderDocument& Document, const UWorldBuilderTerrain& Terrain,
	                const FWorldBuilderCatalogEntry& Entry, const FWorldBuilderObject& Object, const bool bAppears, FAllFound& Found)
	{
		const bool bIsUnit = WorldBuilderOwnedObjects::GetIsUnit(Entry.Category);
		if (Entry.GetIsAircraft() && Object.bIsAirborne)
		{
			return;
		}
		if (bIsUnit && (Object.bIsAirborne || FMath::Abs(Object.LiftCm) > MaxUnitLiftCm))
		{
			Found.InTheAir.Add(Object.Position);
		}
		const float Slope = GetSlope(Terrain, Object.Position);
		if (bIsUnit && Slope > MaxUnitSlope)
		{
			Found.SteepUnits.Add(Object.Position);
		}
		if (GetNeedsFlatGround(Entry.Category) && Slope > MaxBuildingSlope)
		{
			Found.SteepBuildings.Add(Object.Position);
		}
		const TArray<FWorldBuilderStart>& Starts = Document.Header.Starts;
		bool bIsAtStart = false;
		for (int32 Index = 0; Index < Starts.Num(); ++Index)
		{
			// Nobody arrives at a start that stays empty.
			bIsAtStart |= Document.GetUsesStart(Index) && FVector2D::Distance(Starts[Index].Position, Object.Position) < ArrivalRadiusCm;
		}
		// The check of the starts itself already looks at everything with a floor, and measures that by its size.
		if (bIsAtStart && bAppears && not GetNeedsFlatGround(Entry.Category))
		{
			Found.InArrivalPlace.Add(Object.Position);
		}
	}

	void AddIssue(TArray<FWorldBuilderIssue>& Issues, const FFound& Found, const bool bIsError, const FText& Format,
	              const bool bIsCritical = false)
	{
		if (Found.Count > 0)
		{
			Issues.Add({bIsError, FText::Format(Format, Found.Count), Found.First, bIsCritical});
		}
	}

	void AddIssues(const FWorldBuilderDocument& Document, const FAllFound& Found, TArray<FWorldBuilderIssue>& Issues)
	{
		constexpr bool bIsError = true;
		constexpr bool bIsCritical = true;
		AddIssue(Issues, Found.InTheAir, bIsError, LOCTEXT("InTheAir", "{0} {0}|plural(one=unit is,other=units are) not on the "
		                                                   "ground: only aircraft can start in the air."));
		AddIssue(Issues, Found.SteepUnits, bIsError, LOCTEXT("SteepUnits", "{0} placed {0}|plural(one=unit stands,other=units stand) "
		                                                     "on a slope that nothing can leave."));
		AddIssue(Issues, Found.InArrivalPlace, bIsError, LOCTEXT("AtStart", "{0} placed {0}|plural(one=object is,other=objects are) in "
		                                                         "the place where a player arrives: move it 10 m from the start."), bIsCritical);
		AddIssue(Issues, Found.SteepBuildings, not bIsError, LOCTEXT("SteepBuildings", "{0} placed {0}|plural(one=building stands,"
		                                                             "other=buildings stand) on a slope and may hang in the air."));
		AddIssue(Issues, Found.OtherOwner, not bIsError, LOCTEXT("OtherOwner", "{0} placed {0}|plural(one=object belongs,other=objects "
		                                                         "belong) to somebody who is not on this kind of map: the opponent gets it."));
		for (const TPair<EWorldBuilderOwner, FFound>& Each : Found.WithoutStart)
		{
			const FText Name = WorldBuilderOwners::GetName(Each.Key, Document.Header.Type);
			Issues.Add({false, FText::Format(LOCTEXT("WithoutStart", "{0} placed {0}|plural(one=object belongs,other=objects belong) to "
			                                         "{1}, but the map has no such start."), Each.Value.Count, Name), Each.Value.First});
		}
	}

	void CheckLimits(const FWorldBuilderDocument& Document, const UWorldBuilderCatalog& Catalog, TArray<FWorldBuilderIssue>& Issues)
	{
		TMap<EWorldBuilderOwner, int32> LeftOut;
		WorldBuilderOwnedObjects::ListForMatch(Document, Catalog, LeftOut);
		for (const TPair<EWorldBuilderOwner, int32>& Each : LeftOut)
		{
			constexpr bool bIsError = true;
			Issues.Add({bIsError, FText::Format(LOCTEXT("TooMany", "{0} has {1} too many: a match takes {2} units and {3} buildings, "
			                                            "pits and barriers of each owner."),
			                                    WorldBuilderOwners::GetName(Each.Key, Document.Header.Type), Each.Value,
			                                    WorldBuilderOwnedObjects::MaxUnits, WorldBuilderOwnedObjects::MaxBuildings)});
		}
	}
}

void WorldBuilderOwnedObjectCheck::Check(const FWorldBuilderDocument& Document, const UWorldBuilderTerrain& Terrain,
                                         const UWorldBuilderCatalog& Catalog, TArray<FWorldBuilderIssue>& Issues)
{
	using namespace WorldBuilderOwnedObjectCheckPrivate;
	FAllFound Found;
	const TBitArray<> Appearing = WorldBuilderOwnedObjects::FindAppearing(Document, Catalog);
	for (int32 Index = 0; Index < Document.Objects.Num(); ++Index)
	{
		const FWorldBuilderObject& Object = Document.Objects[Index];
		const EWorldBuilderOwner Owner = WorldBuilderOwnedObjects::GetOwner(Document, Catalog, Object);
		if (Owner == EWorldBuilderOwner::None)
		{
			continue;
		}
		CheckOwner(Document, Object, Owner, Found);
		CheckPlace(Document, Terrain, *Catalog.FindEntry(Object.CatalogId), Object, Appearing[Index], Found);
	}
	AddIssues(Document, Found, Issues);
	CheckLimits(Document, Catalog, Issues);
}

const FWorldBuilderObject* WorldBuilderOwnedObjectCheck::FindWrongTarget(const FWorldBuilderDocument& Document,
                                                                         const UWorldBuilderCatalog& Catalog,
                                                                         const FWorldBuilderObjective& Objective)
{
	for (const int32 Key : Objective.Targets)
	{
		const FWorldBuilderObject* const Object = Document.FindObject(Key);
		if (Object && not WorldBuilderOwnedObjects::GetFitsObjective(Document, Catalog, Key, Objective.Kind))
		{
			return Object;
		}
	}
	return nullptr;
}

bool WorldBuilderOwnedObjectCheck::GetHasUnitIn(const FWorldBuilderDocument& Document, const UWorldBuilderCatalog& Catalog,
                                                const FWorldBuilderPoint& Region, const TConstArrayView<EWorldBuilderOwner> Owners)
{
	const bool bHasForce = Document.Mission.GetHasForceIn(Region, [&Document, Owners](const FWorldBuilderGroup& Group)
	{
		return Owners.Contains(WorldBuilderOwnedObjects::GetOwner(Document, Group));
	});
	const auto GetIsThere = [&](const FWorldBuilderObject& Object)
	{
		const FWorldBuilderCatalogEntry* const Entry = Catalog.FindEntry(Object.CatalogId);
		return Entry && WorldBuilderOwnedObjects::GetIsUnit(Entry->Category) && not Entry->GetIsAircraft()
			&& Owners.Contains(WorldBuilderOwnedObjects::GetOwner(Document, Catalog, Object))
			&& Region.GetContains(Object.Position);
	};
	if (bHasForce || not Document.Objects.ContainsByPredicate(GetIsThere))
	{
		return bHasForce;
	}
	// The match leaves out the ones over the limit.
	TMap<EWorldBuilderOwner, int32> LeftOut;
	return WorldBuilderOwnedObjects::ListForMatch(Document, Catalog, LeftOut).ContainsByPredicate([&Document, &GetIsThere](const int32 Index)
	{
		return GetIsThere(Document.Objects[Index]);
	});
}

#undef LOCTEXT_NAMESPACE
