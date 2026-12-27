// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderCopyPlace.h"

#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"

FVector2D WorldBuilderCopyPlace::KeepOnMap(const FBox2D& Covered, const FVector2D& Offset, const double HalfCm)
{
	const FVector2D Least = FVector2D(-HalfCm) - Covered.Min;
	const FVector2D Most = FVector2D(HalfCm) - Covered.Max;
	// What is wider than the map cannot be kept on it.
	return FVector2D(Least.X <= Most.X ? FMath::Clamp(Offset.X, Least.X, Most.X) : Offset.X,
	                 Least.Y <= Most.Y ? FMath::Clamp(Offset.Y, Least.Y, Most.Y) : Offset.Y);
}

FVector2D WorldBuilderCopyPlace::StepBackInCells(const FVector2D& Wanted, const FVector2D& Possible, const double CellCm)
{
	const auto StepBack = [CellCm](const double WantedOne, const double PossibleOne)
	{
		constexpr double SameCm = 0.01;
		const double Excess = WantedOne - PossibleOne;
		const double Cells = FMath::Abs(Excess) > SameCm ? FMath::CeilToDouble(FMath::Abs(Excess) / CellCm) : 0.0;
		return WantedOne - FMath::Sign(Excess) * Cells * CellCm;
	};
	return FVector2D(StepBack(Wanted.X, Possible.X), StepBack(Wanted.Y, Possible.Y));
}

FVector2D WorldBuilderCopyPlace::KeepOnMapInCells(const FBox2D& Covered, const FVector2D& Offset, const double HalfCm, const double CellCm)
{
	const FVector2D Kept = KeepOnMap(Covered, Offset, HalfCm);
	return CellCm > 0.0 ? KeepOnMap(Covered, StepBackInCells(Offset, Kept, CellCm), HalfCm) : Kept;
}

FVector2D WorldBuilderCopyPlace::FindBeside(const FBox2D& Covered, const double OffsetCm, const double HalfCm)
{
	const FVector2D Offset(Covered.Max.X + OffsetCm > HalfCm ? -OffsetCm : OffsetCm,
	                       Covered.Max.Y + OffsetCm > HalfCm ? -OffsetCm : OffsetCm);
	return KeepOnMap(Covered, Offset, HalfCm);
}

FVector2D WorldBuilderCopyPlace::FindFreeBeside(const FBox2D& Covered, const double OffsetCm, const double HalfCm,
                                                const TFunctionRef<bool(const FVector2D& Offset)> GetIsTaken, const bool bIsOnGrid)
{
	constexpr int32 MostSteps = 32;
	const FVector2D First = FindBeside(Covered, OffsetCm, HalfCm);
	const FVector2D Way(Covered.Max.X + OffsetCm > HalfCm ? -OffsetCm : OffsetCm,
	                    Covered.Max.Y + OffsetCm > HalfCm ? -OffsetCm : OffsetCm);
	for (int32 Step = 1; Step <= MostSteps; ++Step)
	{
		// On in the same direction comes first, so that copies near a corner make a row.
		for (const FVector2D& Turned : {Way, -Way, FVector2D(-Way.X, Way.Y), FVector2D(Way.X, -Way.Y)})
		{
			const FVector2D Offset = KeepOnMap(Covered, Turned * Step, HalfCm);
			const bool bIsOffGrid = bIsOnGrid && not Offset.Equals(Turned * Step);
			if (not bIsOffGrid && not GetIsTaken(Offset))
			{
				return Offset;
			}
		}
	}
	return First;
}

FIntPoint FWorldBuilderCopyFinder::GetCell(const FVector2D& Place)
{
	return FIntPoint(FMath::FloorToInt32(Place.X / WorldBuilderCopyPlace::SeenApartCm),
	                 FMath::FloorToInt32(Place.Y / WorldBuilderCopyPlace::SeenApartCm));
}

FWorldBuilderCopyFinder::FWorldBuilderCopyFinder(const TArray<FWorldBuilderObject>& Objects)
	: M_Objects(Objects)
{
	M_Cells.Reserve(Objects.Num());
	for (int32 Index = 0; Index < Objects.Num(); ++Index)
	{
		M_Cells.Add(FCell(Objects[Index].CatalogId, GetCell(Objects[Index].Position)), Index);
	}
}

bool FWorldBuilderCopyFinder::GetHasEqualAt(const FWorldBuilderObject& Like, const FVector2D& Place) const
{
	const FIntPoint Middle = GetCell(Place);
	TArray<int32, TInlineAllocator<8>> Near;
	for (int32 X = Middle.X - 1; X <= Middle.X + 1; ++X)
	{
		for (int32 Y = Middle.Y - 1; Y <= Middle.Y + 1; ++Y)
		{
			M_Cells.MultiFind(FCell(Like.CatalogId, FIntPoint(X, Y)), Near);
		}
	}
	return Near.ContainsByPredicate([this, &Like, &Place](const int32 Index)
	{
		return FVector2D::Distance(M_Objects[Index].Position, Place) <= WorldBuilderCopyPlace::SeenApartCm
			&& FMath::Abs(M_Objects[Index].LiftCm - Like.LiftCm) <= WorldBuilderCopyPlace::SeenApartCm;
	});
}
