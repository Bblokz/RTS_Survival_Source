// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderRosters.h"

#include "RTS_Survival/FactionSystem/Factions/Factions.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingLayout/TrainingLayoutDataAsset.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingLayout/TrainingLayoutSettings.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderOwnedObjects.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderStatementTable.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderUnitRules.h"
#include "WorldBuilderCatalog.h"

namespace WorldBuilderRostersPrivate
{
	/** What the training menu of the game offers to the two German factions. */
	struct FGermanUnits
	{
		TWeakObjectPtr<const UTrainingLayoutDataAsset> Layout;
		TSet<FTrainingOption> StrikeDivision;
		TSet<FTrainingOption> Breakthrough;
	};

	TSet<FTrainingOption> ListUnits(const UTrainingLayoutDataAsset& Layout, const ERTSFaction Faction)
	{
		TSet<FTrainingOption> Units;
		const FTrainingLayoutFaction* const Menu = Layout.FactionLayouts.Find(Faction);
		if (not Menu)
		{
			return Units;
		}
		TArray<FTrainingLayoutSubSection> Parts;
		for (const TPair<ENomadicSubtype, FTrainingLayoutBuilding>& Building : Menu->Buildings)
		{
			Parts.Append(Building.Value.SubSections);
		}
		for (const FTrainingLayoutSubSection& Part : Parts)
		{
			for (const FTrainingLayoutSlot& Slot : Part.Slots)
			{
				Units.Add(Slot.ToTrainingOption());
			}
		}
		return Units;
	}

	const FGermanUnits& GetGermanUnits()
	{
		static FGermanUnits Units;
		const UTrainingLayoutDataAsset* const Layout = UTrainingLayoutSettings::Get()->LoadTrainingLayout();
		if (IsValid(Layout) && Units.Layout.Get() != Layout)
		{
			Units.Layout = Layout;
			Units.StrikeDivision = ListUnits(*Layout, ERTSFaction::GerStrikeDivision);
			Units.Breakthrough = ListUnits(*Layout, ERTSFaction::GerBreakthroughDoctrine);
		}
		return Units;
	}

	bool GetIsTrainedBy(const FWorldBuilderUnitEntry& Unit, const EWorldBuilderEnemyFaction Faction)
	{
		const FGermanUnits& Units = GetGermanUnits();
		const FTrainingOption Option = Unit.Unit.ToTrainingOption();
		const bool bIsOfStrike = Units.StrikeDivision.Contains(Option);
		const bool bIsOfBreakthrough = Units.Breakthrough.Contains(Option);
		if (not bIsOfStrike && not bIsOfBreakthrough)
		{
			return true;
		}
		return Faction == EWorldBuilderEnemyFaction::StrikeDivision ? bIsOfStrike : bIsOfBreakthrough;
	}

	/** Two forces of the same unit become one line with both. */
	void AddUnits(TArray<FWorldBuilderUnits>& Units, const FName Id, const int32 Count)
	{
		FWorldBuilderUnits* const Same = Units.FindByPredicate([Id](const FWorldBuilderUnits& Kind) { return Kind.UnitId == Id; });
		if (Same)
		{
			Same->Count += Count;
			return;
		}
		Units.Add({Id, Count});
	}

	int32 FitGroup(FWorldBuilderGroup& Group, const UWorldBuilderCatalog& Catalog, const EWorldBuilderEnemyFaction Faction)
	{
		constexpr bool bIsEnemy = true;
		int32 Changed = 0;
		TArray<FWorldBuilderUnits> Fitting;
		for (const FWorldBuilderUnits& Kind : Group.Units)
		{
			const FWorldBuilderUnitEntry* const Old = Catalog.FindUnit(Kind.UnitId);
			const FWorldBuilderUnitEntry* const New =
				Old ? WorldBuilderRosters::FindCounterpart(Catalog, *Old, bIsEnemy, Faction) : nullptr;
			AddUnits(Fitting, New ? New->Id : Kind.UnitId, Kind.Count);
			Changed += New && New != Old ? 1 : 0;
		}
		Group.Units = MoveTemp(Fitting);
		return Changed;
	}
}

bool WorldBuilderRosters::GetFits(const FWorldBuilderUnitEntry& Unit, const bool bIsEnemy, const EWorldBuilderEnemyFaction Faction)
{
	if (not bIsEnemy)
	{
		return Unit.bIsForPlayer;
	}
	if (not WorldBuilderEnemyFactions::GetIsGerman(Faction))
	{
		return not Unit.bIsForPlayer;
	}
	return Unit.bIsForPlayer && WorldBuilderRostersPrivate::GetIsTrainedBy(Unit, Faction);
}

bool WorldBuilderRosters::GetFitsEnemy(const FWorldBuilderCatalogEntry& Entry, const UWorldBuilderCatalog& Catalog,
                                       const EWorldBuilderEnemyFaction Faction)
{
	const bool bIsGerman = WorldBuilderEnemyFactions::GetIsGerman(Faction);
	const EWorldBuilderArmy Army = bIsGerman ? EWorldBuilderArmy::German : EWorldBuilderArmy::Soviet;
	if (Entry.Army != Army || not bIsGerman)
	{
		return Entry.Army == Army || Entry.Army == EWorldBuilderArmy::None;
	}
	// wb_catalog_units.py gives a vehicle or squad this name on the map.
	FString UnitId = Entry.Id.ToString();
	const FWorldBuilderUnitEntry* const Unit = UnitId.RemoveFromStart(TEXT("unit_")) ? Catalog.FindUnit(FName(*UnitId)) : nullptr;
	return not Unit || WorldBuilderRostersPrivate::GetIsTrainedBy(*Unit, Faction);
}

const FWorldBuilderUnitEntry* WorldBuilderRosters::FindFirst(const UWorldBuilderCatalog& Catalog, const bool bIsEnemy,
                                                             const EWorldBuilderEnemyFaction Faction)
{
	return Catalog.Units.FindByPredicate([bIsEnemy, Faction](const FWorldBuilderUnitEntry& Unit)
	{
		return GetFits(Unit, bIsEnemy, Faction);
	});
}

const FWorldBuilderUnitEntry* WorldBuilderRosters::FindCounterpart(const UWorldBuilderCatalog& Catalog, const FWorldBuilderUnitEntry& Unit,
                                                                   const bool bIsEnemy, const EWorldBuilderEnemyFaction Faction)
{
	if (GetFits(Unit, bIsEnemy, Faction))
	{
		return &Unit;
	}
	const auto GetKind = [](const FWorldBuilderUnitEntry& Each) { return WorldBuilderUnitRules::GetKind(Each.Unit.ToTrainingOption()); };
	const TOptional<EWorldBuilderUnitKind> Kind = GetKind(Unit);
	// The catalog lists the units of a kind from light to heavy, so the same place among the others is about as strong.
	TArray<const FWorldBuilderUnitEntry*> Alike;
	TArray<const FWorldBuilderUnitEntry*> Fitting;
	for (const FWorldBuilderUnitEntry& Each : Catalog.Units)
	{
		if (GetKind(Each) != Kind)
		{
			continue;
		}
		if (Each.bIsForPlayer == Unit.bIsForPlayer)
		{
			Alike.Add(&Each);
		}
		if (GetFits(Each, bIsEnemy, Faction))
		{
			Fitting.Add(&Each);
		}
	}
	const int32 Place = Alike.IndexOfByPredicate([&Unit](const FWorldBuilderUnitEntry* const Each) { return Each->Id == Unit.Id; });
	if (Fitting.IsEmpty() || Place == INDEX_NONE)
	{
		return FindFirst(Catalog, bIsEnemy, Faction);
	}
	return Fitting[Place * Fitting.Num() / Alike.Num()];
}

bool WorldBuilderRosters::FitUnit(FWorldBuilderStatement& Statement, const EWorldBuilderField Field, const UWorldBuilderCatalog& Catalog,
                                  const EWorldBuilderEnemyFaction Faction)
{
	const bool bIsSearch = Field == EWorldBuilderField::SearchUnit;
	const bool bIsEnemy = (bIsSearch ? Statement.Place.Side : Statement.Side) == EWorldBuilderTriggerSide::Enemy;
	const bool bHasUnit = WorldBuilderStatements::FindField(Statement, Field) != nullptr;
	const FWorldBuilderUnitEntry* const Unit = bHasUnit ? Catalog.FindUnit(Statement.GetUnit(Field)) : nullptr;
	const FWorldBuilderUnitEntry* const Fitting = Unit ? FindCounterpart(Catalog, *Unit, bIsEnemy, Faction) : nullptr;
	if (not Fitting || Fitting == Unit)
	{
		return false;
	}
	Statement.EditUnit(Field) = Fitting->Id;
	return true;
}

int32 WorldBuilderRosters::FitEnemyUnits(FWorldBuilderStatement& Statement, const UWorldBuilderCatalog& Catalog,
                                         const EWorldBuilderEnemyFaction Faction)
{
	const bool bIsOfEnemy = Statement.Side == EWorldBuilderTriggerSide::Enemy;
	const bool bSearchesEnemy = Statement.Place.Side == EWorldBuilderTriggerSide::Enemy;
	int32 Changed = bIsOfEnemy && FitUnit(Statement, EWorldBuilderField::Unit, Catalog, Faction) ? 1 : 0;
	Changed += bSearchesEnemy && FitUnit(Statement, EWorldBuilderField::SearchUnit, Catalog, Faction) ? 1 : 0;
	for (FWorldBuilderNumberStep& Step : Statement.Numbers)
	{
		Changed += FitEnemyUnits(Step.Source, Catalog, Faction);
	}
	return Changed;
}

int32 WorldBuilderRosters::FitEnemies(FWorldBuilderMission& Mission, const UWorldBuilderCatalog& Catalog)
{
	const EWorldBuilderEnemyFaction Faction = Mission.EnemyAI.Faction;
	int32 Changed = 0;
	for (FWorldBuilderGroup& Group : Mission.Groups)
	{
		Changed += Group.GetIsOwn() ? 0 : WorldBuilderRostersPrivate::FitGroup(Group, Catalog, Faction);
	}
	for (FWorldBuilderTrigger& Trigger : Mission.Triggers)
	{
		Trigger.ForEachStatement([&Catalog, &Changed, Faction](FWorldBuilderStatement& Statement)
		{
			Changed += FitEnemyUnits(Statement, Catalog, Faction);
		});
	}
	return Changed;
}

int32 WorldBuilderRosters::CountStrangers(const FWorldBuilderDocument& Document, const UWorldBuilderCatalog& Catalog, FVector2D& OutFirst)
{
	const bool bIsGerman = WorldBuilderEnemyFactions::GetIsGerman(Document.Mission.EnemyAI.Faction);
	const EWorldBuilderArmy Army = bIsGerman ? EWorldBuilderArmy::German : EWorldBuilderArmy::Soviet;
	int32 Count = 0;
	for (const FWorldBuilderObject& Object : Document.Objects)
	{
		const FWorldBuilderCatalogEntry* const Entry =
			WorldBuilderOwnedObjects::GetOwner(Document, Catalog, Object) == EWorldBuilderOwner::Enemy ? Catalog.FindEntry(Object.CatalogId) : nullptr;
		if (not Entry || Entry->Army == EWorldBuilderArmy::None || Entry->Army == Army)
		{
			continue;
		}
		OutFirst = Count == 0 ? Object.Position : OutFirst;
		++Count;
	}
	return Count;
}
