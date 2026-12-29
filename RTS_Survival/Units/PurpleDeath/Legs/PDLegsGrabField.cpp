// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDLegsGrabField.h"

namespace PDLegsGrabFieldPrivate
{
	constexpr double HighestCell = 65534.0;
	constexpr double SmallestArea = 0.0001;
	constexpr double OnEdge = -0.0001;
	// No vehicle is larger; a broken mesh must not eat the memory.
	constexpr int32 MostCells = 400;
	constexpr int32 KernelReach = 1;
}

FPDGrabField FPDGrabField::Build(const TConstArrayView<FVector> Points, const TConstArrayView<uint32> Indices)
{
	using namespace PDLegsGrabFieldPrivate;
	FPDGrabField Field;
	for (const FVector& Point : Points)
	{
		Field.Box += Point;
	}
	if (not Field.Box.IsValid || Indices.Num() < 3)
	{
		return FPDGrabField();
	}
	Field.NumX = FMath::Clamp(FMath::CeilToInt32((Field.Box.Max.X - Field.Box.Min.X) / CellSize), 1, MostCells);
	Field.NumY = FMath::Clamp(FMath::CeilToInt32((Field.Box.Max.Y - Field.Box.Min.Y) / CellSize), 1, MostCells);
	Field.Heights.Init(0, Field.NumX * Field.NumY);
	for (int32 Index = 0; Index + 2 < Indices.Num(); Index += 3)
	{
		Field.AddTriangle(Points[Indices[Index]], Points[Indices[Index + 1]], Points[Indices[Index + 2]]);
	}
	Field.RemoveThinParts();
	Field.MeasureHighest();
	return Field;
}

void FPDGrabField::AddTriangle(const FVector& First, const FVector& Second, const FVector& Third)
{
	using namespace PDLegsGrabFieldPrivate;
	const double Area = (Second.Y - Third.Y) * (First.X - Third.X) + (Third.X - Second.X) * (First.Y - Third.Y);
	if (FMath::Abs(Area) < SmallestArea)
	{
		return;
	}
	const auto GetCellOf = [](const double Value, const double Low, const int32 Num)
	{
		return FMath::Clamp(static_cast<int32>((Value - Low) / CellSize), 0, Num - 1);
	};
	const int32 LowX = GetCellOf(FMath::Min(First.X, FMath::Min(Second.X, Third.X)), Box.Min.X, NumX);
	const int32 HighX = GetCellOf(FMath::Max(First.X, FMath::Max(Second.X, Third.X)), Box.Min.X, NumX);
	const int32 LowY = GetCellOf(FMath::Min(First.Y, FMath::Min(Second.Y, Third.Y)), Box.Min.Y, NumY);
	const int32 HighY = GetCellOf(FMath::Max(First.Y, FMath::Max(Second.Y, Third.Y)), Box.Min.Y, NumY);
	const double Range = FMath::Max(Box.Max.Z - Box.Min.Z, 1.0);
	for (int32 Cell = 0; Cell < (HighX - LowX + 1) * (HighY - LowY + 1); ++Cell)
	{
		const int32 CellX = LowX + Cell % (HighX - LowX + 1);
		const int32 CellY = LowY + Cell / (HighX - LowX + 1);
		const double X = Box.Min.X + (CellX + 0.5) * CellSize;
		const double Y = Box.Min.Y + (CellY + 0.5) * CellSize;
		const double ShareFirst = ((Second.Y - Third.Y) * (X - Third.X) + (Third.X - Second.X) * (Y - Third.Y)) / Area;
		const double ShareSecond = ((Third.Y - First.Y) * (X - Third.X) + (First.X - Third.X) * (Y - Third.Y)) / Area;
		const double ShareThird = 1.0 - ShareFirst - ShareSecond;
		if (ShareFirst < OnEdge || ShareSecond < OnEdge || ShareThird < OnEdge)
		{
			continue;
		}
		const double Height = ShareFirst * First.Z + ShareSecond * Second.Z + ShareThird * Third.Z;
		const double Share = FMath::Clamp((Height - Box.Min.Z) / Range, 0.0, 1.0);
		uint16& Known = Heights[CellY * NumX + CellX];
		Known = FMath::Max(Known, static_cast<uint16>(1.0 + Share * HighestCell));
	}
}

TArray<uint16> FPDGrabField::Filter(const TArray<uint16>& From, const bool bLowest) const
{
	using namespace PDLegsGrabFieldPrivate;
	TArray<uint16> Result;
	Result.Init(0, From.Num());
	constexpr int32 Width = 2 * KernelReach + 1;
	for (int32 Cell = 0; Cell < From.Num(); ++Cell)
	{
		uint16 Value = From[Cell];
		for (int32 Near = 0; Near < Width * Width; ++Near)
		{
			const int32 X = Cell % NumX + Near % Width - KernelReach;
			const int32 Y = Cell / NumX + Near / Width - KernelReach;
			const uint16 Other = X >= 0 && Y >= 0 && X < NumX && Y < NumY ? From[Y * NumX + X] : 0;
			Value = bLowest ? FMath::Min(Value, Other) : FMath::Max(Value, Other);
		}
		Result[Cell] = Value;
	}
	return Result;
}

void FPDGrabField::RemoveThinParts()
{
	// Lowest and then highest of the neighbours: whatever is wider than the kernel comes back exactly.
	Heights = Filter(Filter(Heights, true), false);
}

void FPDGrabField::MeasureHighest()
{
	uint16 Top = 0;
	for (const uint16 Cell : Heights)
	{
		Top = FMath::Max(Top, Cell);
	}
	Highest = GetHeightOf(Top);
}

double FPDGrabField::GetHeightOf(const uint16 Cell) const
{
	using namespace PDLegsGrabFieldPrivate;
	return Cell == 0 ? Nothing : Box.Min.Z + (Cell - 1) / HighestCell * FMath::Max(Box.Max.Z - Box.Min.Z, 1.0);
}

double FPDGrabField::GetHeight(const double X, const double Y) const
{
	return GetHeightOf(GetCell(FMath::FloorToInt32((X - Box.Min.X) / CellSize), FMath::FloorToInt32((Y - Box.Min.Y) / CellSize)));
}
