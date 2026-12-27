// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderTerrainData.h"

void FWorldBuilderTerrainData::Initialise(const FIntPoint& InQuadCount, const TArray<FName>& InLayerNames)
{
	M_VertexCount = InQuadCount + FIntPoint(1, 1);
	M_LayerNames = InLayerNames;
	M_PaintRests.Reset();
	M_RestLayer = INDEX_NONE;
	const int32 VertexTotal = M_VertexCount.X * M_VertexCount.Y;
	M_Heights.Init(0.f, VertexTotal);
	M_Weights.SetNum(M_LayerNames.Num());
	for (int32 Layer = 0; Layer < M_Weights.Num(); ++Layer)
	{
		M_Weights[Layer].Init(Layer == 0 ? FullWeight : 0, VertexTotal);
	}
}

bool FWorldBuilderTerrainData::GetIsValid() const
{
	return M_VertexCount.X > 1 && M_VertexCount.Y > 1 && M_Heights.Num() == M_VertexCount.X * M_VertexCount.Y;
}

int32 FWorldBuilderTerrainData::GetClampedVertexIndex(const int32 X, const int32 Y) const
{
	return GetVertexIndex(FMath::Clamp(X, 0, M_VertexCount.X - 1), FMath::Clamp(Y, 0, M_VertexCount.Y - 1));
}

void FWorldBuilderTerrainData::SetHeight(const int32 X, const int32 Y, const float HeightCm)
{
	M_Heights[GetVertexIndex(X, Y)] = FMath::Clamp(HeightCm, MinHeightCm, MaxHeightCm);
}

float FWorldBuilderTerrainData::GetInterpolatedHeight(const FVector2D& VertexPosition) const
{
	const int32 X = FMath::FloorToInt32(VertexPosition.X);
	const int32 Y = FMath::FloorToInt32(VertexPosition.Y);
	const float FractionX = static_cast<float>(VertexPosition.X - X);
	const float FractionY = static_cast<float>(VertexPosition.Y - Y);
	// The landscape cuts each quad from its first to its last corner, so the corner beside the point decides its triangle.
	const float First = GetHeight(X, Y);
	const float Last = GetHeight(X + 1, Y + 1);
	const bool bIsAlongX = FractionX > FractionY;
	const float Beside = bIsAlongX ? GetHeight(X + 1, Y) : GetHeight(X, Y + 1);
	const float ToBeside = bIsAlongX ? FractionX : FractionY;
	const float ToLast = bIsAlongX ? FractionY : FractionX;
	return First + (Beside - First) * ToBeside + (Last - Beside) * ToLast;
}

float FWorldBuilderTerrainData::GetSlopeDegrees(const int32 X, const int32 Y, const float QuadSizeCm) const
{
	return FMath::RadiansToDegrees(FMath::Atan(GetRise(X, Y).Size() / FMath::Max(QuadSizeCm, UE_KINDA_SMALL_NUMBER)));
}

float FWorldBuilderTerrainData::GetSteepestDegrees(const int32 X, const int32 Y, const float QuadSizeCm) const
{
	const float Here = GetHeight(X, Y);
	const float West = GetHeight(X - 1, Y);
	const float East = GetHeight(X + 1, Y);
	const float South = GetHeight(X, Y - 1);
	const float North = GetHeight(X, Y + 1);
	const float SouthWest = GetHeight(X - 1, Y - 1);
	const float NorthEast = GetHeight(X + 1, Y + 1);
	// The six triangles of the landscape that meet here. Two of them together can seem steeper than either is.
	const FVector2f Rises[] = {
		{East - Here, NorthEast - East}, {NorthEast - North, North - Here}, {Here - West, West - SouthWest},
		{South - SouthWest, Here - South}, {East - Here, Here - South}, {Here - West, North - Here}
	};
	float Most = 0.f;
	for (const FVector2f& Rise : Rises)
	{
		Most = FMath::Max(Most, Rise.Size());
	}
	return FMath::RadiansToDegrees(FMath::Atan(Most / FMath::Max(QuadSizeCm, UE_KINDA_SMALL_NUMBER)));
}

FVector2f FWorldBuilderTerrainData::GetRise(const int32 X, const int32 Y) const
{
	// At the edge of the map there is a neighbour on one side only.
	const auto GetQuads = [](const int32 Place, const int32 Count)
	{
		return static_cast<float>(FMath::Max(FMath::Min(Place + 1, Count - 1) - FMath::Max(Place - 1, 0), 1));
	};
	return FVector2f((GetHeight(X + 1, Y) - GetHeight(X - 1, Y)) / GetQuads(X, M_VertexCount.X),
	                 (GetHeight(X, Y + 1) - GetHeight(X, Y - 1)) / GetQuads(Y, M_VertexCount.Y));
}

void FWorldBuilderTerrainData::SetLayerWeight(const int32 Layer, const int32 VertexIndex, const uint8 NewWeight)
{
	int32 OtherTotal = 0;
	for (int32 Other = 0; Other < M_Weights.Num(); ++Other)
	{
		OtherTotal += Other == Layer ? 0 : M_Weights[Other][VertexIndex];
	}
	const int32 FirstOther = Layer == 0 ? 1 : 0;
	if (not M_Weights.IsValidIndex(FirstOther))
	{
		M_Weights[Layer][VertexIndex] = FullWeight;
		return;
	}
	const int32 Remaining = FullWeight - NewWeight;
	M_Weights[Layer][VertexIndex] = NewWeight;
	if (OtherTotal == 0)
	{
		M_Weights[FirstOther][VertexIndex] = static_cast<uint8>(Remaining);
		return;
	}
	// Rounding every time in favour of the same layer would let the others vanish in a long stroke, so what is rounded differs per step.
	constexpr uint32 GoldenStep = 2654435769u;
	const uint32 Spread = (static_cast<uint32>(NewWeight) + static_cast<uint32>(VertexIndex) * 7u) * GoldenStep;
	const int32 Offset = static_cast<int32>((static_cast<uint64>(Spread) * OtherTotal) >> 32);
	int32 Before = 0;
	int32 Given = 0;
	for (int32 Other = 0; Other < M_Weights.Num(); ++Other)
	{
		if (Other == Layer)
		{
			continue;
		}
		uint8& OtherWeight = M_Weights[Other][VertexIndex];
		Before += OtherWeight;
		const int32 GivenNow = (Before * Remaining + Offset) / OtherTotal;
		OtherWeight = static_cast<uint8>(GivenNow - Given);
		Given = GivenNow;
	}
}

int32 FWorldBuilderTerrainData::TakePaintSteps(const int32 Layer, const int32 VertexIndex, const float Amount)
{
	constexpr float PartsPerStep = 65536.f;
	if (M_RestLayer != Layer || M_PaintRests.Num() != M_Heights.Num())
	{
		M_PaintRests.Init(0, M_Heights.Num());
		M_RestLayer = Layer;
	}
	const int64 Parts = FMath::RoundToInt64(Amount * PartsPerStep) + M_PaintRests[VertexIndex];
	const int64 Steps = Parts / static_cast<int64>(PartsPerStep);
	M_PaintRests[VertexIndex] = static_cast<uint16>(Parts - Steps * static_cast<int64>(PartsPerStep));
	return static_cast<int32>(Steps);
}

int32 FWorldBuilderTerrainData::GetDominantLayer(const int32 VertexIndex) const
{
	int32 Dominant = 0;
	for (int32 Layer = 1; Layer < M_Weights.Num(); ++Layer)
	{
		if (M_Weights[Layer][VertexIndex] > M_Weights[Dominant][VertexIndex])
		{
			Dominant = Layer;
		}
	}
	return Dominant;
}

bool FWorldBuilderTerrainData::GetHasPaintOutside(const TArray<FName>& KnownLayers) const
{
	for (int32 Layer = 0; Layer < M_Weights.Num(); ++Layer)
	{
		const bool bIsKnown = KnownLayers.Contains(M_LayerNames[Layer]);
		if (not bIsKnown && M_Weights[Layer].ContainsByPredicate([](const uint8 Weight) { return Weight > 0; }))
		{
			return true;
		}
	}
	return false;
}
