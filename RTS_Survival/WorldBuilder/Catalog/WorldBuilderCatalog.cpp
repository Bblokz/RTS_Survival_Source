// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderCatalog.h"

#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace WorldBuilderCatalogPrivate
{
	const TCHAR* const CatalogPath = TEXT("/Game/RTS_Survival/WorldBuilder/DA_WorldBuilderCatalog.DA_WorldBuilderCatalog");
}

EWorldBuilderPalette WorldBuilderPalettes::Get(const EWorldBuilderCategory Category)
{
	if (Category >= EWorldBuilderCategory::Doodads)
	{
		return EWorldBuilderPalette::Doodads;
	}
	return Category >= EWorldBuilderCategory::EnemyBuildings ? EWorldBuilderPalette::Units : EWorldBuilderPalette::Objects;
}

const UWorldBuilderCatalog* UWorldBuilderCatalog::Get()
{
	const UWorldBuilderCatalog* Catalog = LoadObject<UWorldBuilderCatalog>(nullptr, WorldBuilderCatalogPrivate::CatalogPath);
	if (not IsValid(Catalog))
	{
		RTSFunctionLibrary::ReportError(TEXT("World builder: DA_WorldBuilderCatalog is missing."));
	}
	return Catalog;
}

const FWorldBuilderCatalogEntry* UWorldBuilderCatalog::FindEntry(const FName Id) const
{
	const int32* const Index = M_EntryIndices.Find(Id);
	if (Index && Entries.IsValidIndex(*Index) && Entries[*Index].Id == Id)
	{
		return &Entries[*Index];
	}
	const int32 Found = Entries.IndexOfByPredicate([Id](const FWorldBuilderCatalogEntry& Entry) { return Entry.Id == Id; });
	if (Found == INDEX_NONE)
	{
		return nullptr;
	}
	M_EntryIndices.Add(Id, Found);
	return &Entries[Found];
}

const FWorldBuilderLandscapeTheme* UWorldBuilderCatalog::FindLandscape(const FName Id) const
{
	return Landscapes.FindByPredicate([Id](const FWorldBuilderLandscapeTheme& Landscape) { return Landscape.Id == Id; });
}

const FWorldBuilderUnitEntry* UWorldBuilderCatalog::FindUnit(const FName Id) const
{
	return Units.FindByPredicate([Id](const FWorldBuilderUnitEntry& Unit) { return Unit.Id == Id; });
}

const FWorldBuilderUnitEntry* UWorldBuilderCatalog::FindFirstUnit(const bool bIsForPlayer) const
{
	return Units.FindByPredicate([bIsForPlayer](const FWorldBuilderUnitEntry& Unit) { return Unit.bIsForPlayer == bIsForPlayer; });
}
