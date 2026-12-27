// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderFill.h"

#include "WorldBuilderTerrainData.h"

namespace WorldBuilderFillPrivate
{
	const FIntPoint Neighbours[] = {FIntPoint(1, 0), FIntPoint(-1, 0), FIntPoint(0, 1), FIntPoint(0, -1)};

	/** Spreads over the ground from one vertex to the next. */
	class FSpreader
	{
	public:
		FSpreader(const FWorldBuilderTerrainData& Terrain, const float QuadSizeCm, const float EdgeDegrees)
			: M_Terrain(Terrain)
			, M_QuadSizeCm(QuadSizeCm)
			, M_EdgeDegrees(EdgeDegrees)
			, M_MostStepCm(QuadSizeCm * FMath::Tan(FMath::DegreesToRadians(EdgeDegrees)))
			, M_Count(Terrain.GetVertexCount())
			, M_Taken(false, Terrain.GetVertexCount().X * Terrain.GetVertexCount().Y)
		{
		}

		FWorldBuilderFillArea Spread(const FIntPoint& Start)
		{
			const bool bIsSlope = GetIsSteep(Start);
			M_Area.bIsEnclosed = true;
			Take(Start);
			// The list grows while it is walked.
			for (int32 Next = 0; Next < M_Area.Vertices.Num(); ++Next)
			{
				const FIntPoint Vertex = GetVertex(M_Area.Vertices[Next]);
				M_Area.bIsEnclosed &= not GetIsMapEdge(Vertex);
				for (const FIntPoint& Step : Neighbours)
				{
					const FIntPoint Neighbour = Vertex + Step;
					if (GetIsFree(Neighbour) && GetIsSteep(Neighbour) == bIsSlope && (bIsSlope || not GetIsBank(Vertex, Neighbour)))
					{
						Take(Neighbour);
					}
				}
			}
			if (not bIsSlope)
			{
				TakeRim();
			}
			return MoveTemp(M_Area);
		}

	private:
		FIntPoint GetVertex(const int32 Index) const { return FIntPoint(Index % M_Count.X, Index / M_Count.X); }

		bool GetIsMapEdge(const FIntPoint& Vertex) const
		{
			return Vertex.X == 0 || Vertex.Y == 0 || Vertex.X == M_Count.X - 1 || Vertex.Y == M_Count.Y - 1;
		}

		bool GetIsFree(const FIntPoint& Vertex) const
		{
			const bool bIsOnMap = Vertex.X >= 0 && Vertex.Y >= 0 && Vertex.X < M_Count.X && Vertex.Y < M_Count.Y;
			return bIsOnMap && not M_Taken[Vertex.Y * M_Count.X + Vertex.X];
		}

		bool GetIsSteep(const FIntPoint& Vertex) const
		{
			return M_Terrain.GetSlopeDegrees(Vertex.X, Vertex.Y, M_QuadSizeCm) > M_EdgeDegrees;
		}

		/** @return Whether the ground between two neighbours is too steep: each by itself can count as flat beside a bank of one quad. */
		bool GetIsBank(const FIntPoint& From, const FIntPoint& To) const
		{
			return FMath::Abs(M_Terrain.GetHeight(To.X, To.Y) - M_Terrain.GetHeight(From.X, From.Y)) > M_MostStepCm;
		}

		void Take(const FIntPoint& Vertex)
		{
			const int32 Index = Vertex.Y * M_Count.X + Vertex.X;
			M_Taken[Index] = true;
			M_Area.Vertices.Add(Index);
			const FIntRect Single(Vertex, Vertex + FIntPoint(1, 1));
			if (M_Area.Rect.Area() <= 0)
			{
				M_Area.Rect = Single;
				return;
			}
			M_Area.Rect.Include(Single.Min);
			M_Area.Rect.Max = M_Area.Rect.Max.ComponentMax(Single.Max);
		}

		/** The foot of a slope counts as steep, so the paint takes one more vertex to reach it. */
		void TakeRim()
		{
			const int32 Inside = M_Area.Vertices.Num();
			for (int32 Index = 0; Index < Inside; ++Index)
			{
				const FIntPoint Vertex = GetVertex(M_Area.Vertices[Index]);
				for (const FIntPoint& Step : Neighbours)
				{
					if (GetIsFree(Vertex + Step))
					{
						Take(Vertex + Step);
					}
				}
			}
		}

		const FWorldBuilderTerrainData& M_Terrain;
		float M_QuadSizeCm;
		float M_EdgeDegrees;
		float M_MostStepCm;
		FIntPoint M_Count;
		TBitArray<> M_Taken;
		FWorldBuilderFillArea M_Area;
	};
}

FWorldBuilderFillArea WorldBuilderFill::FindArea(const FWorldBuilderTerrainData& Terrain, const FVector2D& Place,
                                                 const float QuadSizeCm, const float EdgeDegrees)
{
	if (not Terrain.GetIsValid())
	{
		return FWorldBuilderFillArea();
	}
	const FIntPoint Last = Terrain.GetQuadCount();
	const FIntPoint Start(FMath::Clamp(FMath::RoundToInt32(Place.X), 0, Last.X),
	                      FMath::Clamp(FMath::RoundToInt32(Place.Y), 0, Last.Y));
	return WorldBuilderFillPrivate::FSpreader(Terrain, QuadSizeCm, EdgeDegrees).Spread(Start);
}

void WorldBuilderFill::Paint(FWorldBuilderTerrainData& Terrain, const FWorldBuilderFillArea& Area, const int32 Layer)
{
	if (Layer < 0 || Layer >= Terrain.GetLayerCount())
	{
		return;
	}
	for (const int32 Vertex : Area.Vertices)
	{
		Terrain.SetLayerWeight(Layer, Vertex, FWorldBuilderTerrainData::FullWeight);
	}
}
