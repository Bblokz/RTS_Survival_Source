// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderOwnedUnitChecks.h"

#if RTS_WITH_MAP_TESTS

#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansionEnums.h"
#include "RTS_Survival/Buildings/FieldTrench/RTSFieldTrench.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Skirmish/SkirmishMatchSubsystem.h"
#include "RTS_Survival/Units/Aircraft/AircraftMaster/AAircraftMaster.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderOwnedObjects.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderEditor.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderOwnedUnits.h"

namespace WorldBuilderOwnedUnitChecksPrivate
{
	constexpr double ColumnCm = 2000.0;
	constexpr double RowCm = 2000.0;

	/** @return The first entry of each category with owners and army; twice for aircraft, the second one is for the air. */
	TArray<const FWorldBuilderCatalogEntry*> ListSamples(const UWorldBuilderCatalog& Catalog)
	{
		TArray<const FWorldBuilderCatalogEntry*> Samples;
		for (const FWorldBuilderCatalogEntry& Entry : Catalog.Entries)
		{
			const bool bHasOne = Samples.ContainsByPredicate([&Entry](const FWorldBuilderCatalogEntry* const Sample)
			{
				return Sample->Category == Entry.Category && Sample->Army == Entry.Army;
			});
			if (not Entry.GetHasOwner() || bHasOne)
			{
				continue;
			}
			Samples.Add(&Entry);
			if (Entry.GetIsAircraft())
			{
				Samples.Add(&Entry);
			}
		}
		return Samples;
	}

	/** Soldiers come later than their squad and are actors with an owner of their own. */
	FString DescribeWrongSoldiers(const ASquadController& Squad)
	{
		const int32 SquadOwner = FRTSPlayers::GetOwningPlayerOfActor(&Squad);
		int32 Count = 0;
		for (const ASquadUnit* const Soldier : Squad.GetSquadUnitsForNetRoster())
		{
			if (not IsValid(Soldier))
			{
				continue;
			}
			++Count;
			const int32 SoldierOwner = FRTSPlayers::GetOwningPlayerOfActor(Soldier);
			if (SoldierOwner != SquadOwner)
			{
				return FString::Printf(TEXT("a soldier belongs to player %d"), SoldierOwner);
			}
		}
		return Count > 0 ? FString() : TEXT("no soldiers");
	}

	FString DescribeWrongState(AActor& Actor, const FWorldBuilderCatalogEntry& Entry, const FWorldBuilderObject& Object)
	{
		if (const ABuildingExpansion* const Expansion = Cast<ABuildingExpansion>(&Actor))
		{
			const bool bIsDone = Entry.bSkipsConstruction
				|| Expansion->GetBuildingExpansionStatus() == EBuildingExpansionStatus::BXS_Built;
			return bIsDone ? FString() : TEXT("not built");
		}
		if (const ANomadicVehicle* const Truck = Cast<ANomadicVehicle>(&Actor))
		{
			const bool bIsTruck = Truck->GetNomadicStatus() == ENomadStatus::Truck;
			return bIsTruck == WorldBuilderOwnedObjects::GetIsUnit(Entry.Category) ? FString() : TEXT("truck instead of building or reverse");
		}
		if (const ASquadController* const Squad = Cast<ASquadController>(&Actor))
		{
			return DescribeWrongSoldiers(*Squad);
		}
		if (const AAircraftMaster* const Aircraft = Cast<AAircraftMaster>(&Actor))
		{
			const bool bIsAirborne = Aircraft->GetLandedState() == EAircraftLandingState::Airborne;
			return bIsAirborne == Object.bIsAirborne ? FString() : TEXT("in the air instead of on the ground or reverse");
		}
		return FString();
	}

	/** Barriers without an RTS component have no owner to ask; for those INDEX_NONE is right. */
	int32 FindOwner(const AActor& Actor)
	{
		const ARTSFieldTrench* const Trench = Cast<ARTSFieldTrench>(&Actor);
		return IsValid(Trench) ? Trench->GetOwningPlayer() : FRTSPlayers::GetOwningPlayerOfActor(&Actor);
	}

	FString CheckObject(const UWorldBuilderOwnedUnits& OwnedUnits, const FWorldBuilderObject& Object,
	                    const FWorldBuilderCatalogEntry& Entry, const int32 Player, const bool bMayBeFought)
	{
		if (OwnedUnits.GetPlayerOf(Object.Key) != Player)
		{
			return FString::Printf(TEXT("made for player %d"), OwnedUnits.GetPlayerOf(Object.Key));
		}
		const TArray<AActor*> Actors = OwnedUnits.GetActors(Object.Key);
		if (Actors.IsEmpty())
		{
			// An owner without a player brings nothing at all.
			return Player == INDEX_NONE || bMayBeFought ? FString() : TEXT("gone");
		}
		const int32 Found = FindOwner(*Actors[0]);
		const bool bCanBeNobody = Entry.Category == EWorldBuilderCategory::Barriers;
		if (Found != Player && not (bCanBeNobody && Found == INDEX_NONE))
		{
			return FString::Printf(TEXT("belongs to player %d"), Found);
		}
		return DescribeWrongState(*Actors[0], Entry, Object);
	}
}

FString WorldBuilderOwnedUnitChecks::PlaceSamples(UWorldBuilderEditor& Editor, const FVector2D& Corner,
                                                  const TFunctionRef<void(FName, const FVector2D&)> Place)
{
	using namespace WorldBuilderOwnedUnitChecksPrivate;
	FString Problems;
	const FWorldBuilderDocument& Document = *Editor.GetDocument();
	const FWorldBuilderToolSettings Before = Editor.GetSettings();
	const TArray<const FWorldBuilderCatalogEntry*> Samples = ListSamples(*Editor.GetCatalog());
	const TConstArrayView<EWorldBuilderOwner> Owners = WorldBuilderOwners::Get(Document.Header.Type);
	for (int32 Row = 0; Row < Owners.Num(); ++Row)
	{
		for (int32 Column = 0; Column < Samples.Num(); ++Column)
		{
			const FName Id = Samples[Column]->Id;
			const bool bIsAirborne = Column > 0 && Samples[Column] == Samples[Column - 1];
			const int32 Count = Document.Objects.Num();
			Editor.GetSettings().PlaceOwner = Owners[Row];
			Editor.GetSettings().bPlaceAirborne = bIsAirborne;
			Place(Id, Corner + FVector2D(Row * RowCm, Column * ColumnCm));
			const bool bIsPlaced = Document.Objects.Num() == Count + 1 && Document.Objects.Last().Owner == Owners[Row]
				&& Document.Objects.Last().bIsAirborne == bIsAirborne && Editor.GetObjectRadius(Id) > 0.f;
			Problems += bIsPlaced ? FString() : FString::Printf(TEXT("%s of owner %d; "), *Id.ToString(), static_cast<int32>(Owners[Row]));
		}
	}
	Editor.GetSettings() = Before;
	return Samples.IsEmpty() ? TEXT("the catalog has no units") : Problems;
}

FString WorldBuilderOwnedUnitChecks::CheckMatch(UWorld& World, const FWorldBuilderDocument& Document, const bool bMayBeFought)
{
	using namespace WorldBuilderOwnedUnitChecksPrivate;
	const UWorldBuilderOwnedUnits* const OwnedUnits = World.GetSubsystem<UWorldBuilderOwnedUnits>();
	const UWorldBuilderCatalog* const Catalog = UWorldBuilderCatalog::Get();
	if (not IsValid(OwnedUnits) || not IsValid(Catalog) || not OwnedUnits->GetHasFinished())
	{
		return TEXT("the placed units are not there yet");
	}
	const USkirmishMatchSubsystem* const Match = World.GetSubsystem<USkirmishMatchSubsystem>();
	const TArray<FSkirmishResolvedPlayer> Players = IsValid(Match) ? Match->GetResolvedPlayers() : TArray<FSkirmishResolvedPlayer>();
	FString Problems;
	TMap<EWorldBuilderOwner, int32> LeftOut;
	for (const int32 Index : WorldBuilderOwnedObjects::ListForMatch(Document, *Catalog, LeftOut))
	{
		const FWorldBuilderObject& Object = Document.Objects[Index];
		const EWorldBuilderOwner Owner = WorldBuilderOwnedObjects::GetOwner(Document, *Catalog, Object);
		const int32 Player = WorldBuilderOwnedObjects::GetPlayer(Owner, Document.Header.Type, Players);
		const FString Problem = CheckObject(*OwnedUnits, Object, *Catalog->FindEntry(Object.CatalogId), Player, bMayBeFought);
		Problems += Problem.IsEmpty() ? FString() : FString::Printf(TEXT("%s (owner %d): %s; "), *Object.CatalogId.ToString(),
		                                                            static_cast<int32>(Owner), *Problem);
	}
	return Problems;
}

#endif
