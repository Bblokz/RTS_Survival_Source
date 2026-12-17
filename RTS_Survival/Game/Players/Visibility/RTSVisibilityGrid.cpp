// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTSVisibilityGrid.h"

#include "RTS_Survival/Game/Players/RTSPlayers.h"

namespace RTSVisibilityGridPrivate
{
	// Both clamp before the conversion to an integer: a circle far off the map does not fit one.

	/** @return The first cell index at or above CellCoordinate, not below zero. */
	int32 GetFirstCellFrom(const double CellCoordinate, const int32 CellsPerSide)
	{
		return FMath::CeilToInt32(FMath::Clamp(CellCoordinate, 0.0, static_cast<double>(CellsPerSide)));
	}

	/** @return The last cell index at or below CellCoordinate, not above the last cell. */
	int32 GetLastCellUpTo(const double CellCoordinate, const int32 CellsPerSide)
	{
		return FMath::FloorToInt32(FMath::Clamp(CellCoordinate, -1.0, static_cast<double>(CellsPerSide - 1)));
	}
}

bool FRTSVisibilityGrid::Init(const FVector2D& Center, const float HalfExtent, const int32 CellsPerSide)
{
	if (HalfExtent <= 0.f || CellsPerSide <= 0)
	{
		M_Cells.Reset();
		M_CellsPerSide = 0;
		M_CellSize = 0.0;
		return false;
	}
	const double HalfExtentCm = static_cast<double>(HalfExtent);
	M_CellsPerSide = CellsPerSide;
	M_CellSize = (2.0 * HalfExtentCm) / static_cast<double>(CellsPerSide);
	M_MinCorner = FVector2D(Center.X - HalfExtentCm, Center.Y - HalfExtentCm);
	M_Cells.SetNumZeroed(CellsPerSide * CellsPerSide);
	Clear();
	return true;
}

void FRTSVisibilityGrid::Clear()
{
	if (M_Cells.Num() > 0)
	{
		FMemory::Memzero(M_Cells.GetData(), M_Cells.Num());
	}
}

void FRTSVisibilityGrid::StampCircle(const FVector2D& Location, const float Radius, const uint8 PlayerBitMask)
{
	const uint8 Bits = PlayerBitMask & RTSPlayers::AllPlayersMask;
	if (M_CellsPerSide <= 0 || Radius < 0.f || Bits == 0)
	{
		return;
	}
	const double RadiusCm = static_cast<double>(Radius);
	const double RadiusSquared = RadiusCm * RadiusCm;
	// In cell units, with the centre of cell N at N + 0.5.
	const double CenterX = (Location.X - M_MinCorner.X) / M_CellSize;
	const double CenterY = (Location.Y - M_MinCorner.Y) / M_CellSize;
	const double RadiusInCells = RadiusCm / M_CellSize;
	// Rows whose centre line the circle reaches.
	const int32 FirstRow = RTSVisibilityGridPrivate::GetFirstCellFrom(CenterY - RadiusInCells - 0.5, M_CellsPerSide);
	const int32 LastRow = RTSVisibilityGridPrivate::GetLastCellUpTo(CenterY + RadiusInCells - 0.5, M_CellsPerSide);
	for (int32 Row = FirstRow; Row <= LastRow; ++Row)
	{
		const double RowOffsetCm = (static_cast<double>(Row) + 0.5 - CenterY) * M_CellSize;
		const double HalfChordSquared = RadiusSquared - RowOffsetCm * RowOffsetCm;
		if (HalfChordSquared < 0.0)
		{
			continue;
		}
		// The cells of this row whose centre lies on the chord the circle cuts out of the row's centre line.
		const double HalfChordInCells = FMath::Sqrt(HalfChordSquared) / M_CellSize;
		const int32 FirstColumn = RTSVisibilityGridPrivate::GetFirstCellFrom(
			CenterX - HalfChordInCells - 0.5, M_CellsPerSide);
		const int32 LastColumn = RTSVisibilityGridPrivate::GetLastCellUpTo(
			CenterX + HalfChordInCells - 0.5, M_CellsPerSide);
		uint8* const RowCells = M_Cells.GetData() + Row * M_CellsPerSide;
		for (int32 Column = FirstColumn; Column <= LastColumn; ++Column)
		{
			RowCells[Column] |= Bits;
		}
	}
}

uint8 FRTSVisibilityGrid::GetMaskAtLocation(const FVector2D& Location) const
{
	if (M_CellsPerSide <= 0)
	{
		return 0;
	}
	const double CellX = (Location.X - M_MinCorner.X) / M_CellSize;
	const double CellY = (Location.Y - M_MinCorner.Y) / M_CellSize;
	const double Side = static_cast<double>(M_CellsPerSide);
	// Tested before the conversion to a cell index: locations far off the map do not fit an integer.
	if (not(CellX >= 0.0 && CellY >= 0.0 && CellX < Side && CellY < Side))
	{
		return 0;
	}
	return M_Cells[static_cast<int32>(CellY) * M_CellsPerSide + static_cast<int32>(CellX)];
}

bool FRTSVisibilityGrid::GetIsLocationInside(const FVector2D& Location) const
{
	if (M_CellsPerSide <= 0)
	{
		return false;
	}
	// The same test GetMaskAtLocation reads a cell by.
	const double CellX = (Location.X - M_MinCorner.X) / M_CellSize;
	const double CellY = (Location.Y - M_MinCorner.Y) / M_CellSize;
	const double Side = static_cast<double>(M_CellsPerSide);
	return CellX >= 0.0 && CellY >= 0.0 && CellX < Side && CellY < Side;
}
