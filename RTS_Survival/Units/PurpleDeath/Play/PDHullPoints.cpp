// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDHullPoints.h"

#include "Chaos/Triangle.h"
#include "Chaos/TriangleMeshImplicitObject.h"
#include "Components/PrimitiveComponent.h"
#include "PhysicsEngine/BodySetup.h"
#include "UObject/ObjectKey.h"

namespace PDHullPointsPrivate
{
	// Between two points on a small mesh; a large one gets this many cells along its longest side.
	constexpr float LeastSpacingCm = 20.f;
	constexpr float MostCellsAlong = 48.f;
	// From further away nobody asks for the exact distance, only for the way there.
	constexpr double ExactWithinCm = 2000.0;
	// A long thin triangle is not cut finer than this along one side.
	constexpr int32 MostCuts = 200;

	using FPoints = TArray<FVector3f>;

	/** Keeps the first point in every cell, so that a finely modelled wheel does not get more points than a plate. */
	class FSpreader
	{
	public:
		explicit FSpreader(const float InSpacingCm) : M_SpacingCm(InSpacingCm) {}

		void AddTriangle(const FVector& A, const FVector& B, const FVector& C)
		{
			const double Longest = FMath::Max3(FVector::Dist(A, B), FVector::Dist(B, C), FVector::Dist(C, A));
			const int32 Cuts = FMath::Clamp(FMath::CeilToInt32(Longest / M_SpacingCm), 1, MostCuts);
			for (int32 AlongB = 0; AlongB <= Cuts; ++AlongB)
			{
				for (int32 AlongC = 0; AlongC <= Cuts - AlongB; ++AlongC)
				{
					Add(A + (B - A) * AlongB / Cuts + (C - A) * AlongC / Cuts);
				}
			}
		}

		FPoints&& TakePoints() { return MoveTemp(M_Points); }

	private:
		float M_SpacingCm = 0.f;
		TSet<FIntVector> M_Filled;
		FPoints M_Points;

		void Add(const FVector& Point)
		{
			const FIntVector Cell(FMath::FloorToInt32(Point.X / M_SpacingCm), FMath::FloorToInt32(Point.Y / M_SpacingCm),
			                      FMath::FloorToInt32(Point.Z / M_SpacingCm));
			bool bIsFilled = false;
			M_Filled.Add(Cell, &bIsFilled);
			if (not bIsFilled)
			{
				M_Points.Add(FVector3f(Point));
			}
		}
	};

	FPoints Spread(const UBodySetup& Setup)
	{
		FBox Box(ForceInit);
		for (const Chaos::FTriangleMeshImplicitObjectPtr& Mesh : Setup.TriMeshGeometries)
		{
			if (Mesh.IsValid())
			{
				Box += FBox(FVector(Mesh->BoundingBox().Min()), FVector(Mesh->BoundingBox().Max()));
			}
		}
		if (not Box.IsValid)
		{
			return FPoints();
		}
		FSpreader Spreader(FMath::Max(LeastSpacingCm, static_cast<float>(Box.GetSize().GetMax()) / MostCellsAlong));
		for (const Chaos::FTriangleMeshImplicitObjectPtr& Mesh : Setup.TriMeshGeometries)
		{
			const int32 NumTriangles = Mesh.IsValid() ? Mesh->Elements().GetNumTriangles() : 0;
			for (int32 Triangle = 0; Triangle < NumTriangles; ++Triangle)
			{
				Chaos::FTriangle Corners;
				int32 Unused[3];
				Mesh->GetTransformedTriangle(Triangle, Chaos::FRigidTransform3::Identity, Corners, Unused[0], Unused[1], Unused[2]);
				Spreader.AddTriangle(FVector(Corners[0]), FVector(Corners[1]), FVector(Corners[2]));
			}
		}
		return Spreader.TakePoints();
	}

	/** @return The points of the mesh; made the first time that anybody asks. */
	const FPoints& GetPoints(const UBodySetup& Setup)
	{
		check(IsInGameThread());
		static TMap<TObjectKey<UBodySetup>, FPoints> PointsOfMeshes;
		if (const FPoints* const Known = PointsOfMeshes.Find(&Setup))
		{
			return *Known;
		}
		for (auto It = PointsOfMeshes.CreateIterator(); It; ++It)
		{
			if (It.Key().ResolveObjectPtr() == nullptr)
			{
				It.RemoveCurrent();
			}
		}
		return PointsOfMeshes.Add(&Setup, Spread(Setup));
	}
}

bool PDHullPoints::FindNearest(const UPrimitiveComponent& Part, const FVector& From, FVector& OutPoint)
{
	const UBodySetup* const Setup = const_cast<UPrimitiveComponent&>(Part).GetBodySetup();
	if (not IsValid(Setup) || Setup->GetCollisionTraceFlag() != CTF_UseComplexAsSimple)
	{
		return false;
	}
	if (Part.Bounds.GetBox().ComputeSquaredDistanceToPoint(From) > FMath::Square(PDHullPointsPrivate::ExactWithinCm))
	{
		return false;
	}
	const PDHullPointsPrivate::FPoints& Points = PDHullPointsPrivate::GetPoints(*Setup);
	const FTransform& ToWorld = Part.GetComponentTransform();
	const FVector3f Scale(ToWorld.GetScale3D());
	// Turned like the mesh but in real size, so that distances are true for a stretched mesh too.
	const FVector3f Local(ToWorld.InverseTransformPositionNoScale(From));
	float NearestSquared = TNumericLimits<float>::Max();
	FVector3f Nearest = FVector3f::ZeroVector;
	for (const FVector3f& Point : Points)
	{
		const FVector3f Sized = Point * Scale;
		const float Squared = FVector3f::DistSquared(Sized, Local);
		if (Squared < NearestSquared)
		{
			NearestSquared = Squared;
			Nearest = Sized;
		}
	}
	OutPoint = ToWorld.TransformPositionNoScale(FVector(Nearest));
	return not Points.IsEmpty();
}
