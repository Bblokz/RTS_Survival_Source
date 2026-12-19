#include "RTSVisionBindings.h"

namespace RTSVisionCoverage
{
	constexpr int32 Side = RTSVision::Side;

	// Half-open cell intervals use the same centre convention as StampCircle.
	struct FSpan
	{
		int32 First = 0;
		int32 End = 0;

		static FSpan Chord(const double Centre, const double Radius)
		{
			return {FMath::CeilToInt32(FMath::Clamp(Centre - Radius - 0.5, 0., double(Side))),
				1 + FMath::FloorToInt32(FMath::Clamp(Centre + Radius - 0.5, -1., double(Side - 1)))};
		}
	};

	struct FCircle
	{
		FVector2D Centre = FVector2D::ZeroVector;
		double RadiusSquared = 0.;
		int32 Owner = 0;
		FSpan Rows;

		FCircle(const FRTSVisionSource* Source, const FVector2D& Corner, const double Cell)
		{
			if (not Source || Source->Owner < RTSVision::Host || Source->Owner > RTSVision::Enemy)
			{
				return;
			}
			Owner = Source->Owner;
			Centre = (Source->Location - Corner) / Cell;
			RadiusSquared = FMath::Square(double(Source->Radius));
			Rows = FSpan::Chord(Centre.Y, Source->Radius / Cell);
		}

		FSpan Columns(const int32 Row, const double Cell) const
		{
			if (Row < Rows.First || Row >= Rows.End)
			{
				return {};
			}
			const double Length = RadiusSquared - FMath::Square((Row + 0.5 - Centre.Y) * Cell);
			return Length < 0. ? FSpan() : FSpan::Chord(Centre.X, FMath::Sqrt(Length) / Cell);
		}
	};
}

// Apply only the two exposed edges of each moving chord. Overlap within a seat
// changes its reference count without dirtying the published mask.
void FRTSVisionBindings::Adjust(const FRTSVisionSource* Before, const FRTSVisionSource* After)
{
	using namespace RTSVisionCoverage;
	const double Cell = M_Grid.M_CellSize;
	const FCircle Old(Before, M_Grid.M_MinCorner, Cell);
	const FCircle Next(After, M_Grid.M_MinCorner, Cell);
	const auto Change = [this](const int32 Row, const int32 Owner, const int32 Delta, const FSpan Span)
	{
		if (Span.First >= Span.End || not Owner)
		{
			return;
		}
		StampEdge({Row * Side + Span.First, Row * Side + Span.End, Owner, Delta});
	};
	const int32 First = Before && After ? FMath::Min(Old.Rows.First, Next.Rows.First)
		: Before ? Old.Rows.First : Next.Rows.First;
	const int32 End = FMath::Max(Old.Rows.End, Next.Rows.End);
	for (int32 Row = First; Row < End; ++Row)
	{
		const FSpan Left = Old.Columns(Row, Cell);
		const FSpan Right = Next.Columns(Row, Cell);
		if (Old.Owner == Next.Owner && Left.First == Right.First && Left.End == Right.End)
		{
			continue;
		}
		if (Old.Owner != Next.Owner || Left.End <= Right.First || Right.End <= Left.First)
		{
			Change(Row, Old.Owner, -1, Left);
			Change(Row, Next.Owner, 1, Right);
			continue;
		}
		Change(Row, Old.Owner, -1, {Left.First, Right.First});
		Change(Row, Old.Owner, -1, {Right.End, Left.End});
		Change(Row, Next.Owner, 1, {Right.First, Left.First});
		Change(Row, Next.Owner, 1, {Left.End, Right.End});
	}
}

void FRTSVisionBindings::StampEdge(FEdge Edge)
{
	using namespace RTSVisionCoverage;
	const int32 Base = (Edge.Owner - 1) * Side * Side;
	const uint8 Bit = uint8(1 << (Edge.Owner - 1));
	const int32 Cells = FMath::Min(M_CellBudget, Edge.End - Edge.First);
	M_CellBudget -= Cells;
	const int32 End = Edge.First + Cells;
	for (; Edge.First < End; ++Edge.First)
	{
		int32& Count = M_Coverage[Base + Edge.First];
		Count += Edge.Delta;
		if (Count == (Edge.Delta > 0 ? 1 : 0))
		{
			M_Grid.M_Cells[Edge.First] ^= Bit;
			M_DirtyCells.Add(Edge.First);
		}
	}
	if (Edge.First < Edge.End)
	{
		M_Edges.Add(Edge);
	}
}

void FRTSVisionBindings::ApplyEdges()
{
	while (M_ReadEdge < M_Edges.Num() && M_CellBudget > 0)
	{
		FEdge Edge = M_Edges[M_ReadEdge];
		const int32 Count = FMath::Min(Edge.End - Edge.First, M_CellBudget);
		M_Edges[M_ReadEdge].First += Count;
		M_ReadEdge += int32(M_Edges[M_ReadEdge].First == Edge.End);
		Edge.End = Edge.First + Count;
		StampEdge(Edge);
	}
	if (M_ReadEdge == M_Edges.Num())
	{
		M_Edges.Reset();
		M_ReadEdge = 0;
	}
	else if (M_ReadEdge > M_Edges.Num() / 2)
	{
		M_Edges.RemoveAt(0, M_ReadEdge, EAllowShrinking::No);
		M_ReadEdge = 0;
	}
}
