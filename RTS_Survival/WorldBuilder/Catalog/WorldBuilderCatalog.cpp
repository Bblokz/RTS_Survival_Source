// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderCatalog.h"

#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace WorldBuilderCatalogPrivate
{
	const TCHAR* const CatalogPath = TEXT("/Game/RTS_Survival/WorldBuilder/DA_WorldBuilderCatalog.DA_WorldBuilderCatalog");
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
	return Entries.FindByPredicate([Id](const FWorldBuilderCatalogEntry& Entry) { return Entry.Id == Id; });
}

const FWorldBuilderLandscapeTheme* UWorldBuilderCatalog::FindLandscape(const FName Id) const
{
	return Landscapes.FindByPredicate([Id](const FWorldBuilderLandscapeTheme& Landscape) { return Landscape.Id == Id; });
}

const FWorldBuilderUnitEntry* UWorldBuilderCatalog::FindUnit(const FName Id) const
{
	return Units.FindByPredicate([Id](const FWorldBuilderUnitEntry& Unit) { return Unit.Id == Id; });
}
