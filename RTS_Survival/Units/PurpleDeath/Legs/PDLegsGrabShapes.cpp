// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDLegsGrabShapes.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "PDLegsGrabVehicle.h"
#include "StaticMeshResources.h"

namespace PDLegsGrabShapesPrivate
{
	const TCHAR* const ShapesPath = TEXT("/Game/RTS_Survival/Units/PurpleDeath/Legs/DA_PD_GrabShapes.DA_PD_GrabShapes");
	// The first one that is made for a game camera; the finest only adds bolts.
	constexpr int32 BestLod = 1;
	constexpr double RayStep = 10.0;
	constexpr double RayMargin = 10.0;
}

bool UPDGrabShapes::AddMesh(UStaticMesh* Mesh)
{
#if WITH_EDITOR
	const FStaticMeshRenderData* const RenderData = IsValid(Mesh) ? Mesh->GetRenderData() : nullptr;
	if (not RenderData || RenderData->LODResources.IsEmpty())
	{
		return false;
	}
	const int32 Lod = FMath::Min(PDLegsGrabShapesPrivate::BestLod, RenderData->LODResources.Num() - 1);
	const FStaticMeshLODResources& Resources = RenderData->LODResources[Lod];
	const FPositionVertexBuffer& Positions = Resources.VertexBuffers.PositionVertexBuffer;
	TArray<FVector> Points;
	Points.Reserve(Positions.GetNumVertices());
	for (uint32 Vertex = 0; Vertex < Positions.GetNumVertices(); ++Vertex)
	{
		Points.Add(FVector(Positions.VertexPosition(Vertex)));
	}
	TArray<uint32> Indices;
	Resources.IndexBuffer.GetCopy(Indices);
	FPDGrabField Field = FPDGrabField::Build(Points, Indices);
	if (not Field.GetIsValid())
	{
		return false;
	}
	M_Shapes.Add(TSoftObjectPtr<UStaticMesh>(Mesh), MoveTemp(Field));
	MarkPackageDirty();
	return true;
#else
	return false;
#endif
}

int32 UPDGrabShapes::AddVehicle(const AActor* Vehicle)
{
	int32 NumNew = 0;
	if (not IsValid(Vehicle))
	{
		return NumNew;
	}
	for (const UStaticMeshComponent* const Part : FPDGrabVehicle::FindParts(*Vehicle))
	{
		UStaticMesh* const Mesh = Part->GetStaticMesh();
		const bool bIsNew = not M_Shapes.Contains(TSoftObjectPtr<UStaticMesh>(Mesh));
		NumNew += bIsNew && AddMesh(Mesh) ? 1 : 0;
	}
	return NumNew;
}

UPDGrabShapes* UPDGrabShapes::LoadShapes()
{
	static TWeakObjectPtr<UPDGrabShapes> Shapes;
	static bool bIsMissing = false;
	if (not Shapes.IsValid() && not bIsMissing)
	{
		Shapes = LoadObject<UPDGrabShapes>(nullptr, PDLegsGrabShapesPrivate::ShapesPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
		bIsMissing = not Shapes.IsValid();
	}
	return Shapes.Get();
}

TSharedPtr<const FPDGrabField> UPDGrabShapes::GetShape(const UStaticMeshComponent& Part)
{
	UStaticMesh* const Mesh = Part.GetStaticMesh();
	if (not IsValid(Mesh))
	{
		return nullptr;
	}
	static TMap<TWeakObjectPtr<UStaticMesh>, TSharedPtr<const FPDGrabField>> Known;
	if (const TSharedPtr<const FPDGrabField>* const Before = Known.Find(Mesh))
	{
		return *Before;
	}
	const UPDGrabShapes* const Shapes = LoadShapes();
	const FPDGrabField* const Measured = IsValid(Shapes) ? Shapes->M_Shapes.Find(TSoftObjectPtr<UStaticMesh>(Mesh)) : nullptr;
	TSharedPtr<const FPDGrabField> Field;
	if (Measured)
	{
		Field = MakeShared<const FPDGrabField>(*Measured);
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("DA_PD_GrabShapes has no shape of %s: claws feel its collision instead."), *Mesh->GetName());
		Field = FeelCollision(Part);
	}
	Known.Add(Mesh, Field);
	return Field;
}

TSharedPtr<const FPDGrabField> UPDGrabShapes::FeelCollision(const UStaticMeshComponent& Part)
{
	using namespace PDLegsGrabShapesPrivate;
	const FBox Box = Part.GetStaticMesh()->GetBoundingBox();
	const FTransform& Place = Part.GetComponentTransform();
	const int32 NumX = FMath::CeilToInt32(Box.GetSize().X / RayStep) + 1;
	const int32 NumY = FMath::CeilToInt32(Box.GetSize().Y / RayStep) + 1;
	const FCollisionQueryParams Params(SCENE_QUERY_STAT(PurpleDeathGrabShape), true);
	TArray<FVector> Points;
	TArray<bool> IsHit;
	for (int32 Ray = 0; Ray < NumX * NumY; ++Ray)
	{
		const FVector Below(Box.Min.X + Ray % NumX * RayStep, Box.Min.Y + Ray / NumX * RayStep, Box.Min.Z - RayMargin);
		const FVector Above(Below.X, Below.Y, Box.Max.Z + RayMargin);
		FHitResult Hit;
		// The component is asked itself, so nothing else can be in the way.
		const bool bHits = const_cast<UStaticMeshComponent&>(Part).LineTraceComponent(
			Hit, Place.TransformPosition(Above), Place.TransformPosition(Below), Params);
		IsHit.Add(bHits);
		Points.Add(bHits ? Place.InverseTransformPosition(Hit.ImpactPoint) : Box.GetCenter());
	}
	TArray<uint32> Indices;
	for (int32 Ray = 0; Ray < NumX * (NumY - 1); ++Ray)
	{
		if (Ray % NumX == NumX - 1 || not IsHit[Ray] || not IsHit[Ray + 1] || not IsHit[Ray + NumX] || not IsHit[Ray + NumX + 1])
		{
			continue;
		}
		for (const int32 Corner : {Ray, Ray + 1, Ray + NumX, Ray + 1, Ray + NumX + 1, Ray + NumX})
		{
			Indices.Add(Corner);
		}
	}
	FPDGrabField Field = FPDGrabField::Build(Points, Indices);
	return Field.GetIsValid() ? MakeShared<const FPDGrabField>(MoveTemp(Field)) : TSharedPtr<const FPDGrabField>();
}
