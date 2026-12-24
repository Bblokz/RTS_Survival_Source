// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderTerrainData.h"

void FWorldBuilderTerrainData::Initialise(const FIntPoint& InQuadCount, const TArray<FName>& InLayerNames)
{
	M_VertexCount = InQuadCount + FIntPoint(1, 1);
	M_LayerNames = InLayerNames;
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
	const float RunCm = 2.f * FMath::Max(QuadSizeCm, UE_KINDA_SMALL_NUMBER);
	const float SlopeX = (GetHeight(X + 1, Y) - GetHeight(X - 1, Y)) / RunCm;
	const float SlopeY = (GetHeight(X, Y + 1) - GetHeight(X, Y - 1)) / RunCm;
	return FMath::RadiansToDegrees(FMath::Atan(FMath::Sqrt(SlopeX * SlopeX + SlopeY * SlopeY)));
}

void FWorldBuilderTerrainData::SetLayerWeight(const int32 Layer, const int32 VertexIndex, const uint8 NewWeight)
{
	int32 OtherTotal = 0;
	int32 LargestOther = INDEX_NONE;
	for (int32 Other = 0; Other < M_Weights.Num(); ++Other)
	{
		if (Other == Layer)
		{
			continue;
		}
		const uint8 OtherWeight = M_Weights[Other][VertexIndex];
		OtherTotal += OtherWeight;
		if (LargestOther == INDEX_NONE || OtherWeight > M_Weights[LargestOther][VertexIndex])
		{
			LargestOther = Other;
		}
	}
	if (LargestOther == INDEX_NONE)
	{
		M_Weights[Layer][VertexIndex] = FullWeight;
		return;
	}

	const int32 Remaining = FullWeight - NewWeight;
	int32 Assigned = 0;
	for (int32 Other = 0; Other < M_Weights.Num(); ++Other)
	{
		if (Other == Layer)
		{
			continue;
		}
		uint8& OtherWeight = M_Weights[Other][VertexIndex];
		OtherWeight = OtherTotal > 0 ? static_cast<uint8>(OtherWeight * Remaining / OtherTotal) : 0;
		Assigned += OtherWeight;
	}
	// Integer division rounds down; the strongest other layer takes what is left over.
	M_Weights[LargestOther][VertexIndex] += static_cast<uint8>(Remaining - Assigned);
	M_Weights[Layer][VertexIndex] = NewWeight;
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
