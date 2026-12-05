// Copyright (C) 2020-2026 Bas Blokzijl - All rights reserved.
#include "RTSVehicleNavFootprintGeometry.h"

#include "Components/PrimitiveComponent.h"
#include "PhysicsEngine/BodySetup.h"

namespace RTSVehicleNavFootprintGeometryPrivate
{
	// Pieces thinner than this (cm^2) are slivers left by clipping on a shared edge.
	constexpr double MinPieceArea = 100.0;
	// Pieces always reach this far below the ground, so slopes and skirts under the mesh still mark the navmesh.
	constexpr float BelowGroundDepth = 150.f;
	// And at least this far above it.
	constexpr float MinAboveGroundHeight = 150.f;

	void AddWorldPoints(const TArray<FVector>& ElementSpacePoints, const FTransform& ElementTransform,
	                    const FTransform& ComponentTransform, TArray<FVector>& OutWorldPoints)
	{
		for (const FVector& ElementSpacePoint : ElementSpacePoints)
		{
			const FVector ComponentSpacePoint = ElementTransform.TransformPosition(ElementSpacePoint);
			OutWorldPoints.Add(ComponentTransform.TransformPosition(ComponentSpacePoint));
		}
	}

	TArray<FVector> GetBoxCorners(const FVector& Center, const FVector& HalfExtent)
	{
		TArray<FVector> Corners;
		Corners.Reserve(8);
		for (int32 CornerIndex = 0; CornerIndex < 8; ++CornerIndex)
		{
			const FVector Sign((CornerIndex & 1) ? 1.f : -1.f, (CornerIndex & 2) ? 1.f : -1.f,
			                   (CornerIndex & 4) ? 1.f : -1.f);
			Corners.Add(Center + Sign * HalfExtent);
		}
		return Corners;
	}

	/** @return World points of every simple collision element, one array per element. */
	TArray<TArray<FVector>> GetElementWorldPoints(const UPrimitiveComponent& Component)
	{
		TArray<TArray<FVector>> ElementPoints;
		const FTransform& ComponentTransform = Component.GetComponentTransform();
		const UBodySetup* BodySetup = const_cast<UPrimitiveComponent&>(Component).GetBodySetup();
		if (BodySetup != nullptr)
		{
			const FKAggregateGeom& Geometry = BodySetup->AggGeom;
			for (const FKBoxElem& Box : Geometry.BoxElems)
			{
				AddWorldPoints(GetBoxCorners(FVector::ZeroVector, FVector(Box.X, Box.Y, Box.Z) * 0.5f),
				               Box.GetTransform(), ComponentTransform, ElementPoints.AddDefaulted_GetRef());
			}
			for (const FKSphereElem& Sphere : Geometry.SphereElems)
			{
				AddWorldPoints(GetBoxCorners(FVector::ZeroVector, FVector(Sphere.Radius)), Sphere.GetTransform(),
				               ComponentTransform, ElementPoints.AddDefaulted_GetRef());
			}
			for (const FKSphylElem& Capsule : Geometry.SphylElems)
			{
				const FVector HalfExtent(Capsule.Radius, Capsule.Radius, Capsule.Length * 0.5f + Capsule.Radius);
				AddWorldPoints(GetBoxCorners(FVector::ZeroVector, HalfExtent), Capsule.GetTransform(),
				               ComponentTransform, ElementPoints.AddDefaulted_GetRef());
			}
			for (const FKConvexElem& Convex : Geometry.ConvexElems)
			{
				if (Convex.VertexData.Num() < 3)
				{
					continue;
				}
				AddWorldPoints(Convex.VertexData, Convex.GetTransform(), ComponentTransform,
				               ElementPoints.AddDefaulted_GetRef());
			}
		}
		if (ElementPoints.Num() > 0)
		{
			return ElementPoints;
		}
		// No simple collision (complex as simple, or none yet): the local bounds stand in for the whole mesh.
		const FBoxSphereBounds LocalBounds = Component.CalcLocalBounds();
		AddWorldPoints(GetBoxCorners(LocalBounds.Origin, LocalBounds.BoxExtent), FTransform::Identity,
		               ComponentTransform, ElementPoints.AddDefaulted_GetRef());
		return ElementPoints;
	}

	bool TryMakePiece(const TArray<FVector>& WorldPoints, const FRTSNavFootprintBuildSettings& Settings,
	                  FRTSNavFootprintPiece& OutPiece)
	{
		float MinZ = TNumericLimits<float>::Max();
		float MaxZ = TNumericLimits<float>::Lowest();
		TArray<FVector2D> GroundPoints;
		GroundPoints.Reserve(WorldPoints.Num() * 4);
		const float Padding = FMath::Max(0.f, Settings.Padding);
		for (const FVector& WorldPoint : WorldPoints)
		{
			MinZ = FMath::Min(MinZ, static_cast<float>(WorldPoint.Z));
			MaxZ = FMath::Max(MaxZ, static_cast<float>(WorldPoint.Z));
			// A square around each point grows the hull by the padding on every side.
			GroundPoints.Add(FVector2D(WorldPoint.X - Padding, WorldPoint.Y - Padding));
			GroundPoints.Add(FVector2D(WorldPoint.X + Padding, WorldPoint.Y - Padding));
			GroundPoints.Add(FVector2D(WorldPoint.X - Padding, WorldPoint.Y + Padding));
			GroundPoints.Add(FVector2D(WorldPoint.X + Padding, WorldPoint.Y + Padding));
		}
		if (MinZ > Settings.GroundZ + Settings.MaxBottomAboveGround)
		{
			return false;
		}
		OutPiece.Polygon = RTSVehicleNavFootprintGeometry::ComputeConvexHull(MoveTemp(GroundPoints));
		OutPiece.MinZ = FMath::Min(MinZ, Settings.GroundZ) - BelowGroundDepth;
		OutPiece.MaxZ = FMath::Max(MaxZ, Settings.GroundZ + MinAboveGroundHeight);
		return OutPiece.Polygon.Num() >= 3;
	}

	double Cross(const FVector2D& Origin, const FVector2D& A, const FVector2D& B)
	{
		return (A.X - Origin.X) * (B.Y - Origin.Y) - (A.Y - Origin.Y) * (B.X - Origin.X);
	}

	void AddIfLargeEnough(FRTSNavFootprintPiece&& Piece, TArray<FRTSNavFootprintPiece>& OutPieces)
	{
		if (Piece.Polygon.Num() < 3 || RTSVehicleNavFootprintGeometry::GetPolygonArea(Piece.Polygon) < MinPieceArea)
		{
			return;
		}
		OutPieces.Add(MoveTemp(Piece));
	}
}

TArray<FVector2D> RTSVehicleNavFootprintGeometry::ComputeConvexHull(TArray<FVector2D> Points)
{
	using namespace RTSVehicleNavFootprintGeometryPrivate;
	if (Points.Num() < 3)
	{
		return Points;
	}
	Points.Sort([](const FVector2D& A, const FVector2D& B)
	{
		return A.X < B.X || (A.X == B.X && A.Y < B.Y);
	});
	// Andrew's monotone chain.
	TArray<FVector2D> Hull;
	Hull.SetNum(Points.Num() * 2);
	int32 HullCount = 0;
	for (int32 PointIndex = 0; PointIndex < Points.Num(); ++PointIndex)
	{
		while (HullCount >= 2 && Cross(Hull[HullCount - 2], Hull[HullCount - 1], Points[PointIndex]) <= 0.0)
		{
			--HullCount;
		}
		Hull[HullCount++] = Points[PointIndex];
	}
	const int32 LowerHullCount = HullCount + 1;
	for (int32 PointIndex = Points.Num() - 2; PointIndex >= 0; --PointIndex)
	{
		while (HullCount >= LowerHullCount && Cross(Hull[HullCount - 2], Hull[HullCount - 1], Points[PointIndex]) <= 0.0)
		{
			--HullCount;
		}
		Hull[HullCount++] = Points[PointIndex];
	}
	// The last point repeats the first.
	Hull.SetNum(FMath::Max(0, HullCount - 1));
	return Hull;
}

TArray<FVector2D> RTSVehicleNavFootprintGeometry::ClipToHalfPlane(
	const TArray<FVector2D>& Polygon,
	const FVector2D& Normal,
	const double Offset)
{
	TArray<FVector2D> Clipped;
	const int32 PointCount = Polygon.Num();
	for (int32 PointIndex = 0; PointIndex < PointCount; ++PointIndex)
	{
		const FVector2D& Current = Polygon[PointIndex];
		const FVector2D& Next = Polygon[(PointIndex + 1) % PointCount];
		const double CurrentSide = FVector2D::DotProduct(Normal, Current) - Offset;
		const double NextSide = FVector2D::DotProduct(Normal, Next) - Offset;
		if (CurrentSide >= 0.0)
		{
			Clipped.Add(Current);
		}
		if ((CurrentSide >= 0.0) != (NextSide >= 0.0))
		{
			const double Alpha = CurrentSide / (CurrentSide - NextSide);
			Clipped.Add(Current + (Next - Current) * Alpha);
		}
	}
	return Clipped;
}

void RTSVehicleNavFootprintGeometry::SubtractLane(
	const FRTSNavFootprintPiece& Piece,
	const FRTSNavKeepClearLane& Lane,
	TArray<FRTSNavFootprintPiece>& OutPieces)
{
	using namespace RTSVehicleNavFootprintGeometryPrivate;
	if (not Lane.GetIsValid())
	{
		OutPieces.Add(Piece);
		return;
	}
	const FVector2D Along = (Lane.End - Lane.Start).GetSafeNormal();
	const FVector2D Across(-Along.Y, Along.X);
	const double LaneLength = FVector2D::Distance(Lane.Start, Lane.End);
	const double AcrossAtStart = FVector2D::DotProduct(Across, Lane.Start);
	const double AlongAtStart = FVector2D::DotProduct(Along, Lane.Start);

	const auto MakePiece = [&Piece](TArray<FVector2D>&& Polygon)
	{
		FRTSNavFootprintPiece NewPiece;
		NewPiece.Polygon = MoveTemp(Polygon);
		NewPiece.MinZ = Piece.MinZ;
		NewPiece.MaxZ = Piece.MaxZ;
		return NewPiece;
	};
	// Both sides of the lane.
	AddIfLargeEnough(MakePiece(ClipToHalfPlane(Piece.Polygon, Across, AcrossAtStart + Lane.HalfWidth)), OutPieces);
	AddIfLargeEnough(MakePiece(ClipToHalfPlane(Piece.Polygon, -Across, -AcrossAtStart + Lane.HalfWidth)), OutPieces);
	// Inside the strip: behind the lane's start and beyond its end stay blocked.
	TArray<FVector2D> Strip = ClipToHalfPlane(Piece.Polygon, Across, AcrossAtStart - Lane.HalfWidth);
	Strip = ClipToHalfPlane(Strip, -Across, -AcrossAtStart - Lane.HalfWidth);
	if (Strip.Num() < 3)
	{
		return;
	}
	AddIfLargeEnough(MakePiece(ClipToHalfPlane(Strip, -Along, -AlongAtStart)), OutPieces);
	AddIfLargeEnough(MakePiece(ClipToHalfPlane(Strip, Along, AlongAtStart + LaneLength)), OutPieces);
}

void RTSVehicleNavFootprintGeometry::AppendComponentPieces(
	const UPrimitiveComponent& Component,
	const FRTSNavFootprintBuildSettings& Settings,
	TArray<FRTSNavFootprintPiece>& OutPieces)
{
	using namespace RTSVehicleNavFootprintGeometryPrivate;
	for (const TArray<FVector>& WorldPoints : GetElementWorldPoints(Component))
	{
		FRTSNavFootprintPiece Piece;
		if (TryMakePiece(WorldPoints, Settings, Piece))
		{
			OutPieces.Add(MoveTemp(Piece));
		}
	}
}

bool RTSVehicleNavFootprintGeometry::GetIsPointInsideConvexPolygon(const TArray<FVector2D>& Polygon,
                                                                   const FVector2D& Point)
{
	using namespace RTSVehicleNavFootprintGeometryPrivate;
	const int32 PointCount = Polygon.Num();
	if (PointCount < 3)
	{
		return false;
	}
	for (int32 PointIndex = 0; PointIndex < PointCount; ++PointIndex)
	{
		if (Cross(Polygon[PointIndex], Polygon[(PointIndex + 1) % PointCount], Point) < 0.0)
		{
			return false;
		}
	}
	return true;
}

double RTSVehicleNavFootprintGeometry::GetPolygonArea(const TArray<FVector2D>& Polygon)
{
	double TwiceArea = 0.0;
	const int32 PointCount = Polygon.Num();
	for (int32 PointIndex = 0; PointIndex < PointCount; ++PointIndex)
	{
		const FVector2D& Current = Polygon[PointIndex];
		const FVector2D& Next = Polygon[(PointIndex + 1) % PointCount];
		TwiceArea += Current.X * Next.Y - Next.X * Current.Y;
	}
	return FMath::Abs(TwiceArea) * 0.5;
}
