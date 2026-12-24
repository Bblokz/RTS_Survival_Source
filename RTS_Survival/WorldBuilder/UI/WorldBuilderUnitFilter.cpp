// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderUnitFilter.h"

#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderUnitRules.h"

#define LOCTEXT_NAMESPACE "WorldBuilderUnitFilter"

FText WorldBuilderUnitFilters::GetName(const EWorldBuilderUnitFilter Filter)
{
	switch (Filter)
	{
	case EWorldBuilderUnitFilter::Tanks: return LOCTEXT("Tanks", "Tanks");
	case EWorldBuilderUnitFilter::ArmoredCars: return LOCTEXT("ArmoredCars", "Armoured cars");
	case EWorldBuilderUnitFilter::Infantry: return LOCTEXT("Infantry", "Infantry");
	case EWorldBuilderUnitFilter::TeamWeapons: return LOCTEXT("TeamWeapons", "Team weapons");
	case EWorldBuilderUnitFilter::Aircraft: return LOCTEXT("Aircraft", "Aircraft");
	default: return LOCTEXT("All", "All");
	}
}

EWorldBuilderUnitFilter WorldBuilderUnitFilters::GetOf(const FWorldBuilderUnitEntry& Unit)
{
	const TOptional<EWorldBuilderUnitKind> Kind = WorldBuilderUnitRules::GetKind(Unit.Unit.ToTrainingOption());
	if (not Kind.IsSet())
	{
		return EWorldBuilderUnitFilter::All;
	}
	switch (Kind.GetValue())
	{
	case EWorldBuilderUnitKind::LightTanks:
	case EWorldBuilderUnitKind::MediumTanks:
	case EWorldBuilderUnitKind::HeavyTanks:
		return EWorldBuilderUnitFilter::Tanks;
	case EWorldBuilderUnitKind::ArmoredCars: return EWorldBuilderUnitFilter::ArmoredCars;
	case EWorldBuilderUnitKind::Infantry: return EWorldBuilderUnitFilter::Infantry;
	case EWorldBuilderUnitKind::TeamWeapons: return EWorldBuilderUnitFilter::TeamWeapons;
	case EWorldBuilderUnitKind::Aircraft: return EWorldBuilderUnitFilter::Aircraft;
	default: return EWorldBuilderUnitFilter::All;
	}
}

bool WorldBuilderUnitFilters::GetShows(const EWorldBuilderUnitFilter Filter, const EWorldBuilderUnitFilter OfUnit)
{
	return Filter == EWorldBuilderUnitFilter::All || Filter == OfUnit;
}

TArray<EWorldBuilderUnitFilter> WorldBuilderUnitFilters::ListUseful(const TArray<EWorldBuilderUnitFilter>& OfUnits)
{
	TArray<EWorldBuilderUnitFilter> Useful = {EWorldBuilderUnitFilter::All};
	for (int32 Index = 1; Index < static_cast<int32>(EWorldBuilderUnitFilter::Count); ++Index)
	{
		const EWorldBuilderUnitFilter Filter = static_cast<EWorldBuilderUnitFilter>(Index);
		if (OfUnits.Contains(Filter))
		{
			Useful.Add(Filter);
		}
	}
	return Useful;
}

#undef LOCTEXT_NAMESPACE
