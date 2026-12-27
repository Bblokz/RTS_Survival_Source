// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderPathing.h"

#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderOwnedObjects.h"
#include "WorldBuilderMirror.h"

namespace WorldBuilderPathingPrivate
{
	bool GetBlocksVehicles(const EWorldBuilderCategory Category)
	{
		switch (Category)
		{
		case EWorldBuilderCategory::Garrisons:
		case EWorldBuilderCategory::Buildings:
		case EWorldBuilderCategory::Ruins:
		case EWorldBuilderCategory::Industrial:
		case EWorldBuilderCategory::Military:
		case EWorldBuilderCategory::EnemyBuildings:
		case EWorldBuilderCategory::Expansions:
		case EWorldBuilderCategory::WeaponPits:
		case EWorldBuilderCategory::Rocks:
		case EWorldBuilderCategory::CapturePoints:
		case EWorldBuilderCategory::Resources:
			return true;
		default:
			// Trees, fences and props can be crushed or driven around.
			return false;
		}
	}
}

bool WorldBuilderPathing::GetBlocksVehicles(const FWorldBuilderCatalogEntry& Entry)
{
	return Entry.Doodad.bBlocksUnits || WorldBuilderPathingPrivate::GetBlocksVehicles(Entry.Category);
}

FWorldBuilderFoot WorldBuilderPathing::GetFootOnMap(const FWorldBuilderObject& Object, const TFunctionRef<FWorldBuilderFoot(FName)> GetFoot)
{
	const FWorldBuilderFoot Foot = GetFoot(Object.CatalogId);
	const FVector2D Middle = WorldBuilderMirror::GetFootMiddle(Object, [&Foot](const FName) { return Foot.Middle; });
	return FWorldBuilderFoot(Foot.RadiusCm * Object.GetFootScale(), Middle);
}

TArray<FWorldBuilderPathingBlock> WorldBuilderPathing::FindBlocks(
	const FWorldBuilderDocument& Document, const UWorldBuilderCatalog& Catalog, const TFunctionRef<FWorldBuilderFoot(FName)> GetFoot,
	const TFunctionRef<FVector2D(const FVector2D&)> WorldToVertex, const float QuadSizeCm)
{
	TArray<FWorldBuilderPathingBlock> Blocks;
	const TBitArray<> Appearing = WorldBuilderOwnedObjects::FindAppearing(Document, Catalog);
	for (int32 Index = 0; Index < Document.Objects.Num(); ++Index)
	{
		const FWorldBuilderObject& Object = Document.Objects[Index];
		const FWorldBuilderCatalogEntry* const Entry = Catalog.FindEntry(Object.CatalogId);
		if (Entry && GetBlocksVehicles(*Entry) && Appearing[Index])
		{
			const FWorldBuilderFoot Foot = GetFootOnMap(Object, GetFoot);
			const double RadiusCm = Foot.RadiusCm + VehicleRadiusCm;
			Blocks.Add({WorldToVertex(Foot.Middle), RadiusCm / QuadSizeCm});
		}
	}
	return Blocks;
}

void WorldBuilderPathing::BlockSteepGround(const FWorldBuilderTerrainData& Terrain, const float QuadSizeCm,
                                           TArray<EGround>& OutGround)
{
	OutGround.SetNum(Terrain.GetHeights().Num());
	const FIntPoint Count = Terrain.GetVertexCount();
	for (int32 Index = 0; Index < OutGround.Num(); ++Index)
	{
		const float Slope = Terrain.GetSlopeDegrees(Index % Count.X, Index / Count.X, QuadSizeCm);
		OutGround[Index] = Slope > MaxDriveSlope ? EGround::Blocked : EGround::Free;
	}
}

void WorldBuilderPathing::BlockCircle(const FWorldBuilderPathingBlock& Block, const FIntPoint& VertexCount, TArray<EGround>& Ground)
{
	const FVector2D& Vertex = Block.Center;
	const double Radius = Block.Radius;
	const FIntRect Rect(
		FIntPoint(FMath::Max(FMath::FloorToInt32(Vertex.X - Radius), 0), FMath::Max(FMath::FloorToInt32(Vertex.Y - Radius), 0)),
		FIntPoint(FMath::Min(FMath::CeilToInt32(Vertex.X + Radius) + 1, VertexCount.X),
		          FMath::Min(FMath::CeilToInt32(Vertex.Y + Radius) + 1, VertexCount.Y)));
	for (int32 Y = Rect.Min.Y; Y < Rect.Max.Y; ++Y)
	{
		for (int32 X = Rect.Min.X; X < Rect.Max.X; ++X)
		{
			if (FVector2D::Distance(FVector2D(X, Y), Vertex) <= Radius)
			{
				Ground[Y * VertexCount.X + X] = EGround::Blocked;
			}
		}
	}
}

void WorldBuilderPathing::Flood(const TArray<EGround>& Ground, const FWorldBuilderTerrainData& Terrain, const float QuadSizeCm,
                                const int32 First, TBitArray<>& OutReached)
{
	const FIntPoint VertexCount = Terrain.GetVertexCount();
	const TArray<float>& Heights = Terrain.GetHeights();
	const float MaxStepCm = QuadSizeCm * FMath::Tan(FMath::DegreesToRadians(MaxDriveSlope));
	OutReached.Init(false, Ground.Num());
	TArray<int32> Open = {First};
	OutReached[First] = true;
	const auto Visit = [&](const int32 Index, const int32 From)
	{
		if (Ground[Index] == EGround::Free && not OutReached[Index] && FMath::Abs(Heights[Index] - Heights[From]) <= MaxStepCm)
		{
			OutReached[Index] = true;
			Open.Add(Index);
		}
	};
	while (Open.Num() > 0)
	{
		const int32 Index = Open.Pop(EAllowShrinking::No);
		const int32 X = Index % VertexCount.X;
		const int32 Y = Index / VertexCount.X;
		if (X > 0) { Visit(Index - 1, Index); }
		if (X < VertexCount.X - 1) { Visit(Index + 1, Index); }
		if (Y > 0) { Visit(Index - VertexCount.X, Index); }
		if (Y < VertexCount.Y - 1) { Visit(Index + VertexCount.X, Index); }
	}
}

int32 WorldBuilderPathing::GetNearestVertex(const FWorldBuilderTerrainData& Terrain, const FVector2D& Vertex)
{
	return Terrain.GetClampedVertexIndex(FMath::RoundToInt32(Vertex.X), FMath::RoundToInt32(Vertex.Y));
}

FWorldBuilderPathingMap WorldBuilderPathing::MakeMap(const FWorldBuilderPathingInput& Input)
{
	FWorldBuilderPathingMap Map;
	Map.VertexCount = Input.Terrain.GetVertexCount();
	TArray<EGround> Ground;
	BlockSteepGround(Input.Terrain, Input.QuadSizeCm, Ground);
	for (const FWorldBuilderPathingBlock& Block : Input.Blocks)
	{
		BlockCircle(Block, Map.VertexCount, Ground);
	}
	TBitArray<> Reached;
	if (Input.FirstStart.IsSet())
	{
		Flood(Ground, Input.Terrain, Input.QuadSizeCm, GetNearestVertex(Input.Terrain, Input.FirstStart.GetValue()), Reached);
	}
	Map.Ground.Init(EWorldBuilderPathing::Free, Ground.Num());
	for (int32 Index = 0; Index < Ground.Num(); ++Index)
	{
		if (Ground[Index] == EGround::Blocked)
		{
			Map.Ground[Index] = EWorldBuilderPathing::Blocked;
			++Map.BlockedCount;
		}
		else if (Input.FirstStart.IsSet() && not Reached[Index])
		{
			Map.Ground[Index] = EWorldBuilderPathing::CutOff;
			++Map.CutOffCount;
		}
	}
	return Map;
}
