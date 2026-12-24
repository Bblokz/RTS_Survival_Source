// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderViewOptions.h"

#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "WorldBuilderEditor.h"

namespace WorldBuilderViewOptionsPrivate
{
	constexpr double CmPerMetre = 100.0;

	double SnapSide(const double Side, const double SizeCm, const double LimitCm)
	{
		const double Cells = FMath::RoundToDouble(Side / SizeCm);
		const double MostCells = FMath::FloorToDouble(FMath::Max(LimitCm, 0.0) / SizeCm);
		return FMath::Clamp(Cells, -MostCells, MostCells) * SizeCm;
	}
}

EWorldBuilderLayer WorldBuilderLayers::Get(const EWorldBuilderPalette Palette)
{
	switch (Palette)
	{
	case EWorldBuilderPalette::Units: return EWorldBuilderLayer::Units;
	case EWorldBuilderPalette::Doodads: return EWorldBuilderLayer::Doodads;
	default: return EWorldBuilderLayer::Objects;
	}
}

TArray<EWorldBuilderLayer> WorldBuilderLayers::GetOfTool(const EWorldBuilderTool Tool)
{
	switch (Tool)
	{
	case EWorldBuilderTool::Objects: return {EWorldBuilderLayer::Objects};
	case EWorldBuilderTool::Units: return {EWorldBuilderLayer::Units};
	case EWorldBuilderTool::Doodads: return {EWorldBuilderLayer::Doodads};
	case EWorldBuilderTool::Roads: return {EWorldBuilderLayer::Roads};
	case EWorldBuilderTool::Light: return {EWorldBuilderLayer::Fog, EWorldBuilderLayer::Lights};
	case EWorldBuilderTool::Starts: return {EWorldBuilderLayer::Starts};
	case EWorldBuilderTool::Points:
	case EWorldBuilderTool::Enemy:
		return {EWorldBuilderLayer::Points};
	case EWorldBuilderTool::Objectives:
	case EWorldBuilderTool::Triggers:
		// They point at forces, regions, units and buildings.
		return {EWorldBuilderLayer::Points, EWorldBuilderLayer::Units};
	default: return {};
	}
}

void FWorldBuilderViewOptions::SetIsShown(const EWorldBuilderLayer Layer, const bool bIsShown)
{
	M_HiddenLayers = bIsShown ? M_HiddenLayers & ~GetBit(Layer) : M_HiddenLayers | GetBit(Layer);
}

double FWorldBuilderViewOptions::GetGridSizeCm() const
{
	return GridSizeM * WorldBuilderViewOptionsPrivate::CmPerMetre;
}

TConstArrayView<int32> WorldBuilderGrid::GetSizesM()
{
	static const int32 Sizes[] = {1, 2, 5, 10, 20};
	return MakeArrayView(Sizes);
}

FVector2D WorldBuilderGrid::Snap(const FVector2D& Place, const double SizeCm, const double LimitCm)
{
	using namespace WorldBuilderViewOptionsPrivate;
	return SizeCm > 0.0 ? FVector2D(SnapSide(Place.X, SizeCm, LimitCm), SnapSide(Place.Y, SizeCm, LimitCm)) : Place;
}

double WorldBuilderGrid::GetWholeCells(const double DistanceCm, const double SizeCm)
{
	return SizeCm > 0.0 ? FMath::CeilToDouble(DistanceCm / SizeCm) * SizeCm : DistanceCm;
}
