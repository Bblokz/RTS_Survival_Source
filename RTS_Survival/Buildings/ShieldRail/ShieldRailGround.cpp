// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailGround.h"

#include "Engine/World.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"

namespace ShieldRailGroundPrivate
{
	constexpr double CellSize = 100.0;
}

double FShieldRailGround::GetHeight(const FVector2D& Point)
{
	using namespace ShieldRailGroundPrivate;
	const FVector2D InCells = Point / CellSize;
	const FIntPoint Cell(FMath::FloorToInt32(InCells.X), FMath::FloorToInt32(InCells.Y));
	const FVector2D Part(InCells.X - Cell.X, InCells.Y - Cell.Y);
	return FMath::BiLerp(
		GetGridHeight(Cell), GetGridHeight(Cell + FIntPoint(1, 0)),
		GetGridHeight(Cell + FIntPoint(0, 1)), GetGridHeight(Cell + FIntPoint(1, 1)), Part.X, Part.Y);
}

FVector2D FShieldRailGround::GetRange(const FVector2D& Centre, const double YawDegrees, const FVector2D& HalfExtent)
{
	constexpr int32 StepCount = 6;
	FVector2D Range(UE_DOUBLE_BIG_NUMBER, -UE_DOUBLE_BIG_NUMBER);
	for (int32 StepX = 0; StepX <= StepCount; ++StepX)
	{
		for (int32 StepY = 0; StepY <= StepCount; ++StepY)
		{
			const FVector2D Local = HalfExtent * (FVector2D(StepX, StepY) * 2.0 / StepCount - FVector2D(1.0));
			const double Height = GetHeight(Centre + Local.GetRotated(YawDegrees));
			Range.X = FMath::Min(Range.X, Height);
			Range.Y = FMath::Max(Range.Y, Height);
		}
	}
	return Range;
}

double FShieldRailGround::GetGridHeight(const FIntPoint& Cell)
{
	if (const float* Known = M_Heights.Find(Cell))
	{
		return *Known;
	}
	constexpr double TraceReach = 30000.0;
	const UWorld* World = M_World.Get();
	const FVector2D Point = FVector2D(Cell) * ShieldRailGroundPrivate::CellSize;
	FHitResult Hit;
	if (IsValid(World) && World->LineTraceSingleByChannel(
		Hit, FVector(Point, TraceReach), FVector(Point, -TraceReach), COLLISION_TRACE_LANDSCAPE))
	{
		M_LastHeight = Hit.ImpactPoint.Z;
	}
	return M_Heights.Add(Cell, M_LastHeight);
}
