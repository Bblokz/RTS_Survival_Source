// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderBrush.h"

#include "WorldBuilderTerrainData.h"

namespace WorldBuilderBrushPrivate
{
	// Height that a brush at full strength adds per second.
	constexpr float FullStrengthRaiseCmPerSecond = 1500.f;
	// How fast flatten and smooth close the gap to their target at full strength.
	constexpr float FullStrengthBlendPerSecond = 9.f;
	constexpr float FullStrengthPaintPerSecond = 8.f;
	constexpr float NoiseWavelengthVertices = 9.f;
	constexpr float NoiseFineWavelengthVertices = 3.5f;
	constexpr float NoiseFineShare = 0.35f;
	// Width of a cliff's wall in vertices. Narrower walls show the squares of the terrain as teeth.
	constexpr float CliffWallVertices = 1.5f;

	float GetBlendAlpha(const FWorldBuilderBrushStamp& Stamp, const float RatePerSecond, const float BrushAlpha)
	{
		return FMath::Clamp(Stamp.Strength * RatePerSecond * Stamp.DeltaSeconds, 0.f, 1.f) * BrushAlpha;
	}

	float GetNeighbourAverage(const TArray<float>& Heights, const FIntRect& Rect, const int32 X, const int32 Y)
	{
		const int32 Width = Rect.Width();
		float Sum = 0.f;
		int32 Count = 0;
		for (int32 OffsetY = -1; OffsetY <= 1; ++OffsetY)
		{
			for (int32 OffsetX = -1; OffsetX <= 1; ++OffsetX)
			{
				const int32 SampleX = FMath::Clamp(X + OffsetX, Rect.Min.X, Rect.Max.X - 1) - Rect.Min.X;
				const int32 SampleY = FMath::Clamp(Y + OffsetY, Rect.Min.Y, Rect.Max.Y - 1) - Rect.Min.Y;
				Sum += Heights[SampleY * Width + SampleX];
				++Count;
			}
		}
		return Sum / Count;
	}

	TArray<float> CopyHeights(const FWorldBuilderTerrainData& Terrain, const FIntRect& Rect)
	{
		TArray<float> Copy;
		Copy.Reserve(Rect.Area());
		for (int32 Y = Rect.Min.Y; Y < Rect.Max.Y; ++Y)
		{
			Copy.Append(&Terrain.GetHeights()[Terrain.GetVertexIndex(Rect.Min.X, Y)], Rect.Width());
		}
		return Copy;
	}

	float GetNoise(const FWorldBuilderBrushStamp& Stamp, const int32 X, const int32 Y)
	{
		const FVector2D Position(X + Stamp.NoiseSeed, Y - Stamp.NoiseSeed);
		const float Coarse = FMath::PerlinNoise2D(Position / NoiseWavelengthVertices);
		const float Fine = FMath::PerlinNoise2D(Position / NoiseFineWavelengthVertices);
		return FMath::Lerp(Coarse, Fine, NoiseFineShare);
	}

	/** @return Where on the way from the stamp before the brush covers the vertex best. */
	FVector2D FindNearestCenter(const FVector2D& Vertex, const FVector2D& From, const FWorldBuilderBrushStamp& Stamp)
	{
		if (Stamp.Shape == EWorldBuilderBrushShape::Circle)
		{
			return FMath::ClosestPointOnSegment2D(Vertex, From, Stamp.Center);
		}
		// For a square the longer one of the two offsets counts. It is least at an end, where one is 0, or where both are equal.
		const FVector2D Way = Stamp.Center - From;
		const FVector2D Offset = Vertex - From;
		const TPair<double, double> Shares[] = {{0.0, 1.0}, {1.0, 1.0}, {Offset.X, Way.X}, {Offset.Y, Way.Y},
			{Offset.X - Offset.Y, Way.X - Way.Y}, {Offset.X + Offset.Y, Way.X + Way.Y}};
		FVector2D Nearest = From;
		for (const TPair<double, double>& Share : Shares)
		{
			const bool bIsPlace = FMath::Abs(Share.Value) > UE_DOUBLE_SMALL_NUMBER;
			const FVector2D Place = From + Way * (bIsPlace ? FMath::Clamp(Share.Key / Share.Value, 0.0, 1.0) : 0.0);
			Nearest = (Vertex - Place).GetAbsMax() < (Vertex - Nearest).GetAbsMax() ? Place : Nearest;
		}
		return Nearest;
	}

	float GetSculptedHeight(const EWorldBuilderSculptMode Mode, const FWorldBuilderBrushStamp& Stamp,
	                        const float Height, const float NeighbourAverage, const FIntPoint& Vertex, const float Alpha)
	{
		const float RaiseCm = Stamp.Strength * FullStrengthRaiseCmPerSecond * Stamp.DeltaSeconds * Alpha;
		switch (Mode)
		{
		case EWorldBuilderSculptMode::Raise:
			return Height + RaiseCm;
		case EWorldBuilderSculptMode::Lower:
			return Height - RaiseCm;
		case EWorldBuilderSculptMode::Smooth:
			return FMath::Lerp(Height, NeighbourAverage, GetBlendAlpha(Stamp, FullStrengthBlendPerSecond, Alpha));
		case EWorldBuilderSculptMode::Flatten:
			return FMath::Lerp(Height, Stamp.StrokeStartHeightCm, GetBlendAlpha(Stamp, FullStrengthBlendPerSecond, Alpha));
		case EWorldBuilderSculptMode::Noise:
			return Height + RaiseCm * GetNoise(Stamp, Vertex.X, Vertex.Y);
		default:
			return Height;
		}
	}
}

float WorldBuilderBrush::GetFalloffAlpha(const FWorldBuilderBrushStamp& Stamp, const FVector2D& VertexPosition)
{
	const FVector2D Offset = VertexPosition - Stamp.Center;
	const double Distance = Stamp.Shape == EWorldBuilderBrushShape::Circle
		                        ? Offset.Size()
		                        : FMath::Max(FMath::Abs(Offset.X), FMath::Abs(Offset.Y));
	const float Share = static_cast<float>(Distance) / FMath::Max(Stamp.Radius, UE_KINDA_SMALL_NUMBER);
	if (Share >= 1.f)
	{
		return 0.f;
	}
	const float FalloffShare = FMath::Clamp(Stamp.Falloff, 0.f, 1.f);
	const float SolidShare = 1.f - FalloffShare;
	if (Share <= SolidShare)
	{
		return 1.f;
	}
	return FMath::SmoothStep(0.f, 1.f, (1.f - Share) / FalloffShare);
}

FIntRect WorldBuilderBrush::GetStampRect(const FWorldBuilderTerrainData& Terrain, const FWorldBuilderBrushStamp& Stamp)
{
	FIntRect Rect(FMath::FloorToInt32(Stamp.Center.X - Stamp.Radius), FMath::FloorToInt32(Stamp.Center.Y - Stamp.Radius),
	              FMath::CeilToInt32(Stamp.Center.X + Stamp.Radius) + 1, FMath::CeilToInt32(Stamp.Center.Y + Stamp.Radius) + 1);
	Rect.Clip(Terrain.GetVertexRect());
	return Rect.Width() > 0 && Rect.Height() > 0 ? Rect : FIntRect();
}

FIntRect WorldBuilderBrush::UnionRects(const FIntRect& First, const FIntRect& Second)
{
	if (First.Area() <= 0)
	{
		return Second;
	}
	if (Second.Area() <= 0)
	{
		return First;
	}
	FIntRect Result = First;
	Result.Union(Second);
	return Result;
}

FIntRect WorldBuilderBrush::Sculpt(FWorldBuilderTerrainData& Terrain, const EWorldBuilderSculptMode Mode,
                                   const FWorldBuilderBrushStamp& Stamp)
{
	using namespace WorldBuilderBrushPrivate;
	if (Mode == EWorldBuilderSculptMode::Ramp)
	{
		return LayRamp(Terrain, Stamp);
	}
	if (Mode == EWorldBuilderSculptMode::CliffUp || Mode == EWorldBuilderSculptMode::CliffDown)
	{
		return LayCliff(Terrain, Stamp, Mode == EWorldBuilderSculptMode::CliffUp);
	}
	const FIntRect Rect = GetStampRect(Terrain, Stamp);
	const bool bNeedsNeighbours = Mode == EWorldBuilderSculptMode::Smooth;
	// Smoothing must read the heights from before this stamp, or it drags the ground along the scan direction.
	const TArray<float> Before = bNeedsNeighbours ? CopyHeights(Terrain, Rect) : TArray<float>();
	for (int32 Y = Rect.Min.Y; Y < Rect.Max.Y; ++Y)
	{
		for (int32 X = Rect.Min.X; X < Rect.Max.X; ++X)
		{
			const float Alpha = GetFalloffAlpha(Stamp, FVector2D(X, Y));
			if (Alpha <= 0.f)
			{
				continue;
			}
			const float Average = bNeedsNeighbours ? GetNeighbourAverage(Before, Rect, X, Y) : 0.f;
			Terrain.SetHeight(X, Y, GetSculptedHeight(Mode, Stamp, Terrain.GetHeight(X, Y), Average, FIntPoint(X, Y), Alpha));
		}
	}
	return Rect;
}

FIntRect WorldBuilderBrush::Paint(FWorldBuilderTerrainData& Terrain, const int32 Layer, const FWorldBuilderBrushStamp& Stamp)
{
	using namespace WorldBuilderBrushPrivate;
	if (Layer < 0 || Layer >= Terrain.GetLayerCount())
	{
		return FIntRect();
	}
	const FIntRect Rect = GetStampRect(Terrain, Stamp);
	constexpr int32 FullWeight = FWorldBuilderTerrainData::FullWeight;
	for (int32 Y = Rect.Min.Y; Y < Rect.Max.Y; ++Y)
	{
		for (int32 X = Rect.Min.X; X < Rect.Max.X; ++X)
		{
			const float Alpha = GetBlendAlpha(Stamp, FullStrengthPaintPerSecond, GetFalloffAlpha(Stamp, FVector2D(X, Y)));
			const int32 OldWeight = Terrain.GetWeight(Layer, X, Y);
			if (Alpha <= 0.f || OldWeight == FullWeight)
			{
				continue;
			}
			const int32 Vertex = Terrain.GetVertexIndex(X, Y);
			const int32 Added = Terrain.TakePaintSteps(Layer, Vertex, (FullWeight - OldWeight) * Alpha);
			if (Added > 0)
			{
				Terrain.SetLayerWeight(Layer, Vertex, static_cast<uint8>(FMath::Min(OldWeight + Added, FullWeight)));
			}
		}
	}
	return Rect;
}

FIntRect WorldBuilderBrush::LayRamp(FWorldBuilderTerrainData& Terrain, const FWorldBuilderBrushStamp& Stamp)
{
	const FVector2D Along = Stamp.Center - Stamp.StrokeStart;
	const double LengthSquared = Along.SizeSquared();
	if (LengthSquared < 1.0)
	{
		return FIntRect();
	}
	FWorldBuilderBrushStamp StartStamp = Stamp;
	StartStamp.Center = Stamp.StrokeStart;
	const FIntRect Rect = UnionRects(GetStampRect(Terrain, Stamp), GetStampRect(Terrain, StartStamp));
	for (int32 Y = Rect.Min.Y; Y < Rect.Max.Y; ++Y)
	{
		for (int32 X = Rect.Min.X; X < Rect.Max.X; ++X)
		{
			const FVector2D Vertex(X, Y);
			const double Share = FMath::Clamp(FVector2D::DotProduct(Vertex - Stamp.StrokeStart, Along) / LengthSquared, 0.0, 1.0);
			FWorldBuilderBrushStamp LocalStamp = Stamp;
			LocalStamp.Center = WorldBuilderBrushPrivate::FindNearestCenter(Vertex, Stamp.StrokeStart, Stamp);
			const float Alpha = GetFalloffAlpha(LocalStamp, Vertex);
			const float RampHeight = FMath::Lerp(Stamp.StrokeStartHeightCm, Stamp.RampEndHeightCm, static_cast<float>(Share));
			Terrain.SetHeight(X, Y, FMath::Lerp(Terrain.GetHeight(X, Y), RampHeight, Alpha));
		}
	}
	return Rect;
}

TArray<FWorldBuilderBrushStamp> WorldBuilderBrush::Spread(const FWorldBuilderBrushStamp& Stamp)
{
	// So near each other their middles make one line, also with a hard edge.
	constexpr double StepInRadii = 0.5;
	// Enough for the smallest brush in one frame from corner to corner of the largest map; small ones are quick.
	constexpr int32 MaxStamps = 8192;
	const FVector2D From = Stamp.PreviousCenter.Get(Stamp.Center);
	const double Step = FMath::Max(static_cast<double>(Stamp.Radius), 1.0) * StepInRadii;
	const int32 Count = FMath::Clamp(FMath::CeilToInt32(FVector2D::Distance(From, Stamp.Center) / Step), 1, MaxStamps);
	TArray<FWorldBuilderBrushStamp> Stamps;
	Stamps.Init(Stamp, Count);
	for (int32 Index = 0; Index < Count; ++Index)
	{
		Stamps[Index].Center = FMath::Lerp(From, Stamp.Center, static_cast<double>(Index + 1) / Count);
		Stamps[Index].DeltaSeconds = Stamp.DeltaSeconds / Count;
	}
	return Stamps;
}

TArray<FWorldBuilderBrushStamp> WorldBuilderBrush::Spread(const FWorldBuilderBrushStamp& Stamp, const EWorldBuilderSculptMode Mode)
{
	const bool bCoversWay = Mode == EWorldBuilderSculptMode::Ramp || Mode == EWorldBuilderSculptMode::CliffUp
		|| Mode == EWorldBuilderSculptMode::CliffDown;
	return bCoversWay ? TArray<FWorldBuilderBrushStamp>{Stamp} : Spread(Stamp);
}

FIntRect WorldBuilderBrush::LayCliff(FWorldBuilderTerrainData& Terrain, const FWorldBuilderBrushStamp& Stamp, const bool bUp)
{
	FWorldBuilderBrushStamp Wall = Stamp;
	Wall.Falloff = FMath::Min(WorldBuilderBrushPrivate::CliffWallVertices / FMath::Max(Stamp.Radius, 1.f), 1.f);
	const FVector2D From = Stamp.PreviousCenter.Get(Stamp.Center);
	const FIntRect ToRect = GetStampRect(Terrain, Wall);
	Wall.Center = From;
	const FIntRect Rect = UnionRects(ToRect, GetStampRect(Terrain, Wall));
	const float Level = Stamp.StrokeStartHeightCm + (bUp ? Stamp.CliffHeightCm : -Stamp.CliffHeightCm);
	for (int32 Y = Rect.Min.Y; Y < Rect.Max.Y; ++Y)
	{
		for (int32 X = Rect.Min.X; X < Rect.Max.X; ++X)
		{
			const FVector2D Vertex(X, Y);
			Wall.Center = WorldBuilderBrushPrivate::FindNearestCenter(Vertex, From, Stamp);
			const float Alpha = GetFalloffAlpha(Wall, Vertex);
			if (Alpha <= 0.f)
			{
				continue;
			}
			const float Height = Terrain.GetHeight(X, Y);
			const float Wanted = FMath::Lerp(Stamp.StrokeStartHeightCm, Level, Alpha);
			Terrain.SetHeight(X, Y, bUp ? FMath::Max(Height, Wanted) : FMath::Min(Height, Wanted));
		}
	}
	return Rect;
}

EWorldBuilderSculptMode WorldBuilderBrush::GetReversed(const EWorldBuilderSculptMode Mode)
{
	switch (Mode)
	{
	case EWorldBuilderSculptMode::Raise: return EWorldBuilderSculptMode::Lower;
	case EWorldBuilderSculptMode::Lower: return EWorldBuilderSculptMode::Raise;
	case EWorldBuilderSculptMode::CliffUp: return EWorldBuilderSculptMode::CliffDown;
	case EWorldBuilderSculptMode::CliffDown: return EWorldBuilderSculptMode::CliffUp;
	default: return Mode;
	}
}
