// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderPaintMemory.h"

#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"

namespace WorldBuilderPaintMemoryPrivate
{
	/** @return The same ground with the layers of another one. */
	FWorldBuilderTerrainData MakeConverted(const FWorldBuilderTerrainData& Source, const TArray<FName>& Layers)
	{
		FWorldBuilderTerrainData Converted;
		Converted.Initialise(Source.GetQuadCount(), Layers);
		Converted.GetMutableHeights() = Source.GetHeights();
		WorldBuilderPaint::Convert(Source, Converted);
		return Converted;
	}

	bool GetIsSamePaint(const FWorldBuilderTerrainData& One, const FWorldBuilderTerrainData& Other, const int32 Vertex)
	{
		for (int32 Layer = 0; Layer < One.GetLayerCount(); ++Layer)
		{
			if (One.GetWeights(Layer)[Vertex] != Other.GetWeights(Layer)[Vertex])
			{
				return false;
			}
		}
		return true;
	}
}

void WorldBuilderPaint::Convert(const FWorldBuilderTerrainData& Source, FWorldBuilderTerrainData& Target)
{
	const TArray<FName> LayerNames = Target.GetLayerNames();
	const int32 VertexCount = Source.GetHeights().Num();
	if (LayerNames.IsEmpty() || Target.GetHeights().Num() != VertexCount)
	{
		return;
	}
	TArray<int32> FreeWeight;
	FreeWeight.Init(FWorldBuilderTerrainData::FullWeight, VertexCount);
	for (int32 Layer = 0; Layer < LayerNames.Num(); ++Layer)
	{
		const int32 SourceLayer = Source.GetLayerNames().IndexOfByKey(LayerNames[Layer]);
		TArray<uint8>& Weights = Target.GetMutableWeights(Layer);
		for (int32 Index = 0; Index < VertexCount; ++Index)
		{
			const int32 Weight = SourceLayer == INDEX_NONE ? 0 : Source.GetWeights(SourceLayer)[Index];
			Weights[Index] = static_cast<uint8>(FMath::Min(Weight, FreeWeight[Index]));
			FreeWeight[Index] -= Weights[Index];
		}
	}
	TArray<uint8>& BaseWeights = Target.GetMutableWeights(0);
	for (int32 Index = 0; Index < VertexCount; ++Index)
	{
		BaseWeights[Index] = static_cast<uint8>(BaseWeights[Index] + FreeWeight[Index]);
	}
}

void FWorldBuilderPaintMemory::Change(const TSharedRef<FWorldBuilderDocument>& Document, const FName LandscapeId)
{
	if (M_Document.Pin() != Document)
	{
		M_Left.Reset();
		M_Document = Document;
	}
	FWorldBuilderTerrainData& Ground = Document->Terrain;
	NotePainted(Ground);
	const int32 Before = M_Left.IndexOfByPredicate([LandscapeId](const FLeft& Left) { return Left.LandscapeId == LandscapeId; });
	M_Left.Add({Document->Header.LandscapeId, Ground, TBitArray<>(false, Ground.GetHeights().Num())});
	if (Before != INDEX_NONE)
	{
		Restore(M_Left[Before], Ground);
		M_Left.RemoveAt(Before);
	}
	M_Given = Ground;
}

void FWorldBuilderPaintMemory::NotePainted(const FWorldBuilderTerrainData& Ground)
{
	using namespace WorldBuilderPaintMemoryPrivate;
	M_Left.RemoveAll([&Ground](const FLeft& Left) { return Left.Ground.GetVertexCount() != Ground.GetVertexCount(); });
	if (M_Left.IsEmpty())
	{
		return;
	}
	const FWorldBuilderTerrainData Unpainted = MakeConverted(M_Given, Ground.GetLayerNames());
	for (int32 Vertex = 0; Vertex < Ground.GetHeights().Num(); ++Vertex)
	{
		if (GetIsSamePaint(Ground, Unpainted, Vertex))
		{
			continue;
		}
		for (FLeft& Left : M_Left)
		{
			Left.ArePainted[Vertex] = true;
		}
	}
}

void FWorldBuilderPaintMemory::Restore(const FLeft& Left, FWorldBuilderTerrainData& Ground)
{
	FWorldBuilderTerrainData Restored = WorldBuilderPaintMemoryPrivate::MakeConverted(Ground, Left.Ground.GetLayerNames());
	for (int32 Layer = 0; Layer < Left.Ground.GetLayerCount(); ++Layer)
	{
		const TArray<uint8>& Old = Left.Ground.GetWeights(Layer);
		TArray<uint8>& Weights = Restored.GetMutableWeights(Layer);
		for (int32 Vertex = 0; Vertex < Weights.Num(); ++Vertex)
		{
			Weights[Vertex] = Left.ArePainted[Vertex] ? Weights[Vertex] : Old[Vertex];
		}
	}
	Ground = MoveTemp(Restored);
}
