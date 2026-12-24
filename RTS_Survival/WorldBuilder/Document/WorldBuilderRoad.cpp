// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderRoad.h"

#include "Algo/BinarySearch.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderTerrainData.h"

namespace WorldBuilderRoadPrivate
{
	// Bounds for the straight pieces between two points of a road.
	constexpr double PieceCm = 50.0;
	constexpr int32 MinPieces = 8;
	constexpr int32 MaxPieces = 512;
	// The road looks this far ahead and back for its direction.
	constexpr double DirectionReachCm = 60.0;

	constexpr double LevelStepCm = 100.0;
	constexpr double BankWidthCm = 500.0;
	// The flat part is a little wider than the road.
	constexpr double RoadMarginCm = 75.0;
	// How many steps along the road its height is averaged over, to both sides.
	constexpr int32 SmoothReach = 12;
	constexpr int32 SmoothRounds = 2;

	/** Centripetal Catmull-Rom: passes through every point without loops, also when the points lie at uneven distances. */
	FVector2D GetSplinePlace(const FVector2D (&P)[4], const double Alpha)
	{
		constexpr double SmallestStep = 1.e-3;
		double T[4] = {0.0, 0.0, 0.0, 0.0};
		for (int32 Index = 1; Index < 4; ++Index)
		{
			T[Index] = T[Index - 1] + FMath::Max(FMath::Sqrt(FVector2D::Distance(P[Index - 1], P[Index])), SmallestStep);
		}
		const double Time = FMath::Lerp(T[1], T[2], Alpha);
		const auto Blend = [Time](const FVector2D& From, const FVector2D& To, const double Start, const double End)
		{
			return From * ((End - Time) / (End - Start)) + To * ((Time - Start) / (End - Start));
		};
		const FVector2D A1 = Blend(P[0], P[1], T[0], T[1]);
		const FVector2D A2 = Blend(P[1], P[2], T[1], T[2]);
		const FVector2D A3 = Blend(P[2], P[3], T[2], T[3]);
		return Blend(Blend(A1, A2, T[0], T[2]), Blend(A2, A3, T[1], T[3]), T[1], T[2]);
	}

	/** The heights along the road without its bumps; both ends keep their height, so the road meets the ground there. */
	void SmoothHeights(TArray<float>& Heights)
	{
		for (int32 Round = 0; Round < SmoothRounds; ++Round)
		{
			const TArray<float> Before = Heights;
			for (int32 Index = 0; Index < Heights.Num(); ++Index)
			{
				const int32 Reach = FMath::Min3(Index, Heights.Num() - 1 - Index, SmoothReach);
				float Sum = 0.f;
				for (int32 Near = Index - Reach; Near <= Index + Reach; ++Near)
				{
					Sum += Before[Near];
				}
				Heights[Index] = Sum / (2 * Reach + 1);
			}
		}
	}

	/** For every vertex of the terrain near a road: how far the road is, and how high there. */
	struct FRoadDistances
	{
		FIntRect Rect;
		TArray<float> Distances;
		TArray<float> Heights;

		void Add(const FVector2D& Place, const float Height, const double Reach)
		{
			FIntRect Near(FMath::FloorToInt32(Place.X - Reach), FMath::FloorToInt32(Place.Y - Reach),
			              FMath::CeilToInt32(Place.X + Reach) + 1, FMath::CeilToInt32(Place.Y + Reach) + 1);
			Near.Clip(Rect);
			for (int32 Y = Near.Min.Y; Y < Near.Max.Y; ++Y)
			{
				for (int32 X = Near.Min.X; X < Near.Max.X; ++X)
				{
					const int32 Index = (Y - Rect.Min.Y) * Rect.Width() + X - Rect.Min.X;
					const float Distance = static_cast<float>(FVector2D::Distance(FVector2D(X, Y), Place));
					if (Distance < Distances[Index])
					{
						Distances[Index] = Distance;
						Heights[Index] = Height;
					}
				}
			}
		}
	};
}

// ----------------------------------------------------------------------------------------------------------- Curve

FWorldBuilderRoadCurve::FWorldBuilderRoadCurve(const TArray<FVector2D>& Points)
{
	if (Points.Num() < 2)
	{
		return;
	}
	M_Positions.Add(Points[0]);
	M_PointBefore.Add(0);
	M_Distances.Add(0.0);
	for (int32 First = 0; First < Points.Num() - 1; ++First)
	{
		AddPiece(Points, First);
	}
}

void FWorldBuilderRoadCurve::AddPiece(const TArray<FVector2D>& Points, const int32 First)
{
	using namespace WorldBuilderRoadPrivate;
	const FVector2D From = Points[First];
	const FVector2D To = Points[First + 1];
	// The road goes straight on beyond its ends.
	const FVector2D Before = First > 0 ? Points[First - 1] : From * 2.0 - To;
	const FVector2D After = Points.IsValidIndex(First + 2) ? Points[First + 2] : To * 2.0 - From;
	const FVector2D Around[4] = {Before, From, To, After};
	const int32 Count = FMath::Clamp(FMath::CeilToInt32(FVector2D::Distance(From, To) / PieceCm), MinPieces, MaxPieces);
	for (int32 Index = 1; Index <= Count; ++Index)
	{
		const FVector2D Place = Index == Count ? To : GetSplinePlace(Around, static_cast<double>(Index) / Count);
		M_Distances.Add(M_Distances.Last() + FVector2D::Distance(M_Positions.Last(), Place));
		M_Positions.Add(Place);
		M_PointBefore.Add(First);
	}
}

FVector2D FWorldBuilderRoadCurve::GetPosition(const double Distance) const
{
	if (M_Positions.IsEmpty())
	{
		return FVector2D::ZeroVector;
	}
	const int32 After = FMath::Clamp(Algo::LowerBound(M_Distances, Distance), 1, M_Distances.Num() - 1);
	const double Length = M_Distances[After] - M_Distances[After - 1];
	const double Alpha = Length > UE_DOUBLE_SMALL_NUMBER ? (Distance - M_Distances[After - 1]) / Length : 0.0;
	return FMath::Lerp(M_Positions[After - 1], M_Positions[After], FMath::Clamp(Alpha, 0.0, 1.0));
}

double FWorldBuilderRoadCurve::GetDistanceOfPoint(const int32 Point) const
{
	if (Point <= 0 || M_Distances.IsEmpty())
	{
		return 0.0;
	}
	// The last place that belongs to the piece before the point is the point itself.
	return M_Distances[Algo::UpperBound(M_PointBefore, Point - 1) - 1];
}

FVector2D FWorldBuilderRoadCurve::GetDirection(const double Distance) const
{
	const double Reach = WorldBuilderRoadPrivate::DirectionReachCm;
	const FVector2D Way = GetPosition(FMath::Min(Distance + Reach, GetLength())) - GetPosition(FMath::Max(Distance - Reach, 0.0));
	const FVector2D Direction = Way.GetSafeNormal();
	return Direction.IsZero() ? FVector2D(1.0, 0.0) : Direction;
}

double FWorldBuilderRoadCurve::FindNearest(const FVector2D& Place, FVector2D& OutPosition, int32& OutPoint) const
{
	double Nearest = TNumericLimits<double>::Max();
	OutPoint = INDEX_NONE;
	for (int32 Index = 1; Index < M_Positions.Num(); ++Index)
	{
		const FVector2D OnPiece = FMath::ClosestPointOnSegment2D(Place, M_Positions[Index - 1], M_Positions[Index]);
		const double Distance = FVector2D::Distance(OnPiece, Place);
		if (Distance < Nearest)
		{
			Nearest = Distance;
			OutPosition = OnPiece;
			OutPoint = M_PointBefore[Index];
		}
	}
	return Nearest;
}

// ----------------------------------------------------------------------------------------------------------- Roads

const FWorldBuilderRoad* WorldBuilderRoads::Find(const TArray<FWorldBuilderRoad>& Roads, const int32 Key)
{
	return Roads.FindByPredicate([Key](const FWorldBuilderRoad& Road) { return Road.Key == Key; });
}

float WorldBuilderRoads::GetDefaultWidthCm(const EWorldBuilderRoadKind Kind)
{
	switch (Kind)
	{
	case EWorldBuilderRoadKind::Cobbles: return 700.f;
	case EWorldBuilderRoadKind::Gravel: return 520.f;
	case EWorldBuilderRoadKind::CartTrack: return 420.f;
	case EWorldBuilderRoadKind::Footpath: return 220.f;
	default: return 900.f;
	}
}

float WorldBuilderRoads::GetRepeatInWidths(const EWorldBuilderRoadKind Kind)
{
	// The pictures of the streets are 1 by 3.6, those of the dirt paths 1 by 2.
	constexpr float Street = 3.6f;
	constexpr float Path = 2.f;
	return Kind == EWorldBuilderRoadKind::Gravel || Kind == EWorldBuilderRoadKind::CartTrack
		       || Kind == EWorldBuilderRoadKind::Footpath ? Path : Street;
}

void WorldBuilderRoads::LevelGround(FWorldBuilderTerrainData& Terrain, const FWorldBuilderRoad& Road,
                                    const FVector2D& FirstVertexCm, const double QuadSizeCm)
{
	using namespace WorldBuilderRoadPrivate;
	if (Road.Points.Num() < 2 || QuadSizeCm <= 0.0)
	{
		return;
	}
	const FWorldBuilderRoadCurve Curve(Road.Points);
	const int32 Count = FMath::CeilToInt32(Curve.GetLength() / LevelStepCm) + 1;
	const auto GetVertex = [&](const int32 Step)
	{
		return (Curve.GetPosition(Step * LevelStepCm) - FirstVertexCm) / QuadSizeCm;
	};
	TArray<float> Heights;
	for (int32 Step = 0; Step < Count; ++Step)
	{
		Heights.Add(Terrain.GetInterpolatedHeight(GetVertex(Step)));
	}
	SmoothHeights(Heights);
	const double FlatWidth = (Road.WidthCm * 0.5 + RoadMarginCm) / QuadSizeCm;
	const double BankWidth = BankWidthCm / QuadSizeCm;
	FRoadDistances Near;
	Near.Rect = Terrain.GetVertexRect();
	Near.Distances.Init(TNumericLimits<float>::Max(), Near.Rect.Area());
	Near.Heights.Init(0.f, Near.Rect.Area());
	for (int32 Step = 0; Step < Count; ++Step)
	{
		Near.Add(GetVertex(Step), Heights[Step], FlatWidth + BankWidth);
	}
	for (int32 Index = 0; Index < Near.Distances.Num(); ++Index)
	{
		const double Bank = (Near.Distances[Index] - FlatWidth) / BankWidth;
		if (Bank >= 1.0)
		{
			continue;
		}
		const float Alpha = static_cast<float>(1.0 - FMath::SmoothStep(0.0, 1.0, FMath::Max(Bank, 0.0)));
		const FIntPoint Vertex(Index % Near.Rect.Width(), Index / Near.Rect.Width());
		Terrain.SetHeight(Vertex.X, Vertex.Y, FMath::Lerp(Terrain.GetHeight(Vertex.X, Vertex.Y), Near.Heights[Index], Alpha));
	}
}
