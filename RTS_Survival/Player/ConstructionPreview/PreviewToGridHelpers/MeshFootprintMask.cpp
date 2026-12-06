// Copyright (C) Bas Blokzijl - All rights reserved.
#include "MeshFootprintMask.h"

#include "Engine/StaticMesh.h"
#include "StaticMeshResources.h"
#include "RTS_Survival/DeveloperSettings.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

TSharedPtr<const FMeshFootprintMask> FMeshFootprintMaskCache::GetOrBuild(const UStaticMesh* Mesh)
{
	if (not IsValid(Mesh) || Mesh->GetRenderData() == nullptr)
	{
		return nullptr;
	}
	TMap<FObjectKey, FCachedMask>& Cache = GetCache();
	const FObjectKey MeshKey(Mesh);
	if (const FCachedMask* Cached = Cache.Find(MeshKey))
	{
		if (Cached->SourceRenderData == Mesh->GetRenderData())
		{
			return Cached->Mask;
		}
	}

	TSharedRef<FMeshFootprintMask> NewMask = MakeShared<FMeshFootprintMask>();
	if (not TryBuildFromTriangles(*Mesh, *NewMask))
	{
		RTSFunctionLibrary::ReportError(
			"The footprint of " + Mesh->GetName() + " falls back to its bounds: its vertex data is not readable."
			"\n Enable Allow CPU Access on the mesh so the footprint follows its outline."
			"\n See FMeshFootprintMaskCache::GetOrBuild");
		BuildFromBounds(*Mesh, *NewMask);
	}
	FCachedMask& Entry = Cache.FindOrAdd(MeshKey);
	Entry.Mask = NewMask;
	Entry.SourceRenderData = Mesh->GetRenderData();
	return Entry.Mask;
}

TMap<FObjectKey, FMeshFootprintMaskCache::FCachedMask>& FMeshFootprintMaskCache::GetCache()
{
	static TMap<FObjectKey, FCachedMask> Cache;
	return Cache;
}

bool FMeshFootprintMaskCache::TryBuildFromTriangles(const UStaticMesh& Mesh, FMeshFootprintMask& OutMask)
{
	using namespace DeveloperSettings::GamePlay::Construction::FieldDefense;
	const FStaticMeshRenderData* RenderData = Mesh.GetRenderData();
	if (RenderData == nullptr || RenderData->LODResources.Num() == 0)
	{
		return false;
	}
	// The best LOD that is loaded; LOD0 unless the mesh streamed it out.
	const int32 LodIndex = FMath::Clamp(RenderData->GetCurrentFirstLODIdx(0), 0, RenderData->LODResources.Num() - 1);
	const FStaticMeshLODResources& Lod = RenderData->LODResources[LodIndex];
	const FPositionVertexBuffer& Positions = Lod.VertexBuffers.PositionVertexBuffer;
	const bool bHasCpuData = (not FPlatformProperties::RequiresCookedData())
		|| (Positions.GetAllowCPUAccess() && Lod.IndexBuffer.GetAllowCPUAccess());
	const int32 NumVertices = Positions.GetNumVertices();
	if (not bHasCpuData || NumVertices == 0 || Positions.GetVertexData() == nullptr)
	{
		return false;
	}
	const FIndexArrayView Indices = Lod.IndexBuffer.GetArrayView();
	if (Indices.Num() < 3)
	{
		return false;
	}

	const FBox LocalBounds = Mesh.GetBoundingBox();
	const float CellSize = FootprintMaskCellSize;
	const FVector2f MaskOrigin(LocalBounds.Min.X - CellSize, LocalBounds.Min.Y - CellSize);
	const int32 CellsX = FMath::CeilToInt((LocalBounds.Max.X - LocalBounds.Min.X) / CellSize) + 2;
	const int32 CellsY = FMath::CeilToInt((LocalBounds.Max.Y - LocalBounds.Min.Y) / CellSize) + 2;
	if (CellsX <= 0 || CellsY <= 0)
	{
		return false;
	}
	TBitArray<> Covered(false, CellsX * CellsY);

	for (int32 IndexStart = 0; IndexStart + 2 < Indices.Num(); IndexStart += 3)
	{
		const FVector3f& A = Positions.VertexPosition(Indices[IndexStart]);
		const FVector3f& B = Positions.VertexPosition(Indices[IndexStart + 1]);
		const FVector3f& C = Positions.VertexPosition(Indices[IndexStart + 2]);
		// Buried skirts below the ground line are not part of what the player sees.
		if (FMath::Max3(A.Z, B.Z, C.Z) < FootprintVisibleMinZ)
		{
			continue;
		}
		RasterizeTriangle(FVector2f(A.X, A.Y), FVector2f(B.X, B.Y), FVector2f(C.X, C.Y),
		                  MaskOrigin, CellSize, CellsX, CellsY, Covered);
	}

	OutMask.CellSize = CellSize;
	OutMask.CoveredCellCenters.Reset();
	for (TConstSetBitIterator<> It(Covered); It; ++It)
	{
		const int32 CellIndex = It.GetIndex();
		const int32 CellX = CellIndex % CellsX;
		const int32 CellY = CellIndex / CellsX;
		OutMask.CoveredCellCenters.Add(MaskOrigin + FVector2f((CellX + 0.5f) * CellSize, (CellY + 0.5f) * CellSize));
	}
	OutMask.bBuiltFromTriangles = OutMask.CoveredCellCenters.Num() > 0;
	return OutMask.bBuiltFromTriangles;
}

void FMeshFootprintMaskCache::BuildFromBounds(const UStaticMesh& Mesh, FMeshFootprintMask& OutMask)
{
	using namespace DeveloperSettings::GamePlay::Construction::FieldDefense;
	const FBox LocalBounds = Mesh.GetBoundingBox();
	const float CellSize = FootprintMaskCellSize;
	OutMask.CellSize = CellSize;
	OutMask.bBuiltFromTriangles = false;
	OutMask.CoveredCellCenters.Reset();
	for (float Y = LocalBounds.Min.Y + CellSize * 0.5f; Y < LocalBounds.Max.Y; Y += CellSize)
	{
		for (float X = LocalBounds.Min.X + CellSize * 0.5f; X < LocalBounds.Max.X; X += CellSize)
		{
			OutMask.CoveredCellCenters.Add(FVector2f(X, Y));
		}
	}
}

void FMeshFootprintMaskCache::RasterizeTriangle(
	const FVector2f& A, const FVector2f& B, const FVector2f& C,
	const FVector2f& MaskOrigin, const float CellSize, const int32 CellsX, const int32 CellsY,
	TBitArray<>& InOutCovered)
{
	// Twice the signed area; walls seen from above have none and add nothing to the silhouette.
	const float DoubleArea = (B.X - A.X) * (C.Y - A.Y) - (B.Y - A.Y) * (C.X - A.X);
	if (FMath::Abs(DoubleArea) < KINDA_SMALL_NUMBER)
	{
		return;
	}
	const float MinX = FMath::Min3(A.X, B.X, C.X);
	const float MaxX = FMath::Max3(A.X, B.X, C.X);
	const float MinY = FMath::Min3(A.Y, B.Y, C.Y);
	const float MaxY = FMath::Max3(A.Y, B.Y, C.Y);
	// Cells whose centre can lie in the triangle's box.
	const int32 FirstX = FMath::Clamp(FMath::CeilToInt((MinX - MaskOrigin.X) / CellSize - 0.5f), 0, CellsX - 1);
	const int32 LastX = FMath::Clamp(FMath::FloorToInt((MaxX - MaskOrigin.X) / CellSize - 0.5f), 0, CellsX - 1);
	const int32 FirstY = FMath::Clamp(FMath::CeilToInt((MinY - MaskOrigin.Y) / CellSize - 0.5f), 0, CellsY - 1);
	const int32 LastY = FMath::Clamp(FMath::FloorToInt((MaxY - MaskOrigin.Y) / CellSize - 0.5f), 0, CellsY - 1);
	const float Sign = DoubleArea > 0.f ? 1.f : -1.f;
	for (int32 CellY = FirstY; CellY <= LastY; ++CellY)
	{
		const float PointY = MaskOrigin.Y + (CellY + 0.5f) * CellSize;
		for (int32 CellX = FirstX; CellX <= LastX; ++CellX)
		{
			const float PointX = MaskOrigin.X + (CellX + 0.5f) * CellSize;
			// Edge functions, all on the inner side (or on an edge) for a point inside.
			const float EdgeAB = ((B.X - A.X) * (PointY - A.Y) - (B.Y - A.Y) * (PointX - A.X)) * Sign;
			const float EdgeBC = ((C.X - B.X) * (PointY - B.Y) - (C.Y - B.Y) * (PointX - B.X)) * Sign;
			const float EdgeCA = ((A.X - C.X) * (PointY - C.Y) - (A.Y - C.Y) * (PointX - C.X)) * Sign;
			if (EdgeAB >= 0.f && EdgeBC >= 0.f && EdgeCA >= 0.f)
			{
				InOutCovered[CellY * CellsX + CellX] = true;
			}
		}
	}
}
