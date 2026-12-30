// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDHeightCells.h"

void FPDHeightCells::Setup(const int32 InNumCells, const float InCellCm)
{
	M_NumCells = InNumCells;
	M_CellCm = InCellCm;
	bM_HasMiddle = false;
	M_Heights.Init(0.f, InNumCells * InNumCells);
	M_Known.Reset();
	M_Known.SetNum(InNumCells * InNumCells);
	M_Unknown.Reset();
}

int32 FPDHeightCells::GetIndex(const FIntPoint& Cell) const
{
	const auto Wrap = [this](const int32 Value) { return ((Value % M_NumCells) + M_NumCells) % M_NumCells; };
	return Wrap(Cell.Y) * M_NumCells + Wrap(Cell.X);
}

FVector2D FPDHeightCells::GetPlace(const FIntPoint& Cell) const
{
	constexpr double ToMiddle = 0.5;
	return FVector2D(Cell.X + ToMiddle, Cell.Y + ToMiddle) * M_CellCm;
}

bool FPDHeightCells::MoveTo(const FVector2D& Middle)
{
	const FIntPoint Cell(FMath::FloorToInt32(Middle.X / M_CellCm), FMath::FloorToInt32(Middle.Y / M_CellCm));
	if (M_NumCells <= 0 || (bM_HasMiddle && Cell == M_Middle))
	{
		return GetHasUnknown();
	}
	bM_HasMiddle = true;
	M_Middle = Cell;
	M_Unknown.Reset();
	const int32 Half = M_NumCells / 2;
	for (int32 Index = 0; Index < M_NumCells * M_NumCells; ++Index)
	{
		const FIntPoint Near = M_Middle + FIntPoint(Index % M_NumCells - Half, Index / M_NumCells - Half);
		const TOptional<FIntPoint>& Known = M_Known[GetIndex(Near)];
		if (not Known.IsSet() || Known.GetValue() != Near)
		{
			M_Unknown.Add(Near);
		}
	}
	M_Unknown.Sort([this](const FIntPoint& Left, const FIntPoint& Right)
	{
		return (Left - M_Middle).SizeSquared() > (Right - M_Middle).SizeSquared();
	});
	return GetHasUnknown();
}

bool FPDHeightCells::TakeUnknown(FIntPoint& OutCell)
{
	if (M_Unknown.IsEmpty())
	{
		return false;
	}
	OutCell = M_Unknown.Pop(EAllowShrinking::No);
	return true;
}

void FPDHeightCells::SetHeight(const FIntPoint& Cell, const float Height)
{
	const int32 Index = GetIndex(Cell);
	M_Heights[Index] = Height;
	M_Known[Index] = Cell;
}

TOptional<float> FPDHeightCells::FindHeight(const FIntPoint& Cell) const
{
	const int32 Index = GetIndex(Cell);
	const bool bIsKnown = M_Known[Index].IsSet() && M_Known[Index].GetValue() == Cell;
	return bIsKnown ? TOptional<float>(M_Heights[Index]) : TOptional<float>();
}

TOptional<float> FPDHeightCells::FindHeightTowardsMiddle(const FIntPoint& Cell) const
{
	const FIntPoint Back = M_Middle - Cell;
	if (Back == FIntPoint::ZeroValue)
	{
		return {};
	}
	// Straight or across, whichever lies nearest to the line to the middle.
	const double Longest = FMath::Max(FMath::Abs(Back.X), FMath::Abs(Back.Y));
	return FindHeight(Cell + FIntPoint(FMath::RoundToInt32(Back.X / Longest), FMath::RoundToInt32(Back.Y / Longest)));
}
