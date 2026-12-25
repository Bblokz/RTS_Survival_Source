// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderObjectCounts.h"

#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "WorldBuilderCatalog.h"

void FWorldBuilderObjectCounts::Add(const FName CatalogId, const int32 Change)
{
	(WorldBuilderObjectCounts::GetIsDoodad(CatalogId) ? Doodads : Objects) += Change;
}

int32 FWorldBuilderObjectCounts::GetRoomFor(const FName CatalogId) const
{
	const bool bIsDoodad = WorldBuilderObjectCounts::GetIsDoodad(CatalogId);
	return FMath::Max(bIsDoodad ? WorldBuilderLimits::MaxDoodads - Doodads : WorldBuilderLimits::MaxObjects - Objects, 0);
}

bool FWorldBuilderObjectCounts::GetFits() const
{
	return Objects <= WorldBuilderLimits::MaxObjects && Doodads <= WorldBuilderLimits::MaxDoodads;
}

bool WorldBuilderObjectCounts::GetIsDoodad(const FName CatalogId)
{
	const UWorldBuilderCatalog* const Catalog = UWorldBuilderCatalog::Get();
	const FWorldBuilderCatalogEntry* const Entry = IsValid(Catalog) ? Catalog->FindEntry(CatalogId) : nullptr;
	return Entry && Entry->GetPalette() == EWorldBuilderPalette::Doodads;
}

FWorldBuilderObjectCounts WorldBuilderObjectCounts::Count(const TArray<FWorldBuilderObject>& Objects)
{
	// A map has thousands of things of a few hundred kinds.
	TMap<FName, int32> OfKinds;
	for (const FWorldBuilderObject& Object : Objects)
	{
		++OfKinds.FindOrAdd(Object.CatalogId);
	}
	FWorldBuilderObjectCounts Counts;
	for (const TPair<FName, int32>& OfKind : OfKinds)
	{
		Counts.Add(OfKind.Key, OfKind.Value);
	}
	return Counts;
}
