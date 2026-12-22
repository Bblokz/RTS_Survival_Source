// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderObjectStage.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInterface.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderTerrain.h"
#include "WorldBuilderObjectModel.h"
#include "WorldBuilderPlacement.h"

namespace WorldBuilderObjectStagePrivate
{
	const TCHAR* const LineMeshPath = TEXT("/Engine/BasicShapes/Cube.Cube");
	const TCHAR* const LineMaterialPath = TEXT("/Game/RTS_Survival/WorldBuilder/Materials/M_WB_Guide.M_WB_Guide");
	constexpr double LineMeshSize = 100.0;
	constexpr float LineLiftCm = 25.f;
	constexpr int32 ColorFloats = 3;
	constexpr int32 MinRingSegments = 32;
	constexpr int32 MaxRingSegments = 160;
	constexpr float RingSegmentCm = 200.f;
	// Lines have the width they are given up to this distance from the camera.
	constexpr double FullWidthDistanceCm = 5000.0;
}

AWorldBuilderObjectStage::AWorldBuilderObjectStage()
{
	PrimaryActorTick.bCanEverTick = false;
	M_Lines = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Lines"));
	SetRootComponent(M_Lines);
	M_Lines->SetMobility(EComponentMobility::Movable);
	M_Lines->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	M_Lines->SetCanEverAffectNavigation(false);
	M_Lines->SetCastShadow(false);
	M_Lines->SetNumCustomDataFloats(WorldBuilderObjectStagePrivate::ColorFloats);
}

void AWorldBuilderObjectStage::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (IsValid(M_Models))
	{
		M_Models->CloseHiddenWorld();
	}
	Super::EndPlay(EndPlayReason);
}

void AWorldBuilderObjectStage::Init(const UWorldBuilderCatalog& Catalog, const UWorldBuilderTerrain& Terrain)
{
	using namespace WorldBuilderObjectStagePrivate;
	M_Catalog = &Catalog;
	M_Terrain = &Terrain;
	M_Models = NewObject<UWorldBuilderModelLibrary>(this);
	M_Lines->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, LineMeshPath));
	M_Lines->SetMaterial(0, LoadObject<UMaterialInterface>(nullptr, LineMaterialPath));
}

bool AWorldBuilderObjectStage::GetIsValidCatalog() const
{
	if (IsValid(M_Catalog))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, TEXT("M_Catalog"), TEXT("GetIsValidCatalog"), this);
	return false;
}

bool AWorldBuilderObjectStage::GetIsValidTerrain() const
{
	if (IsValid(M_Terrain))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, TEXT("M_Terrain"), TEXT("GetIsValidTerrain"), this);
	return false;
}

bool AWorldBuilderObjectStage::GetIsValidModels() const
{
	if (IsValid(M_Models))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, TEXT("M_Models"), TEXT("GetIsValidModels"), this);
	return false;
}

void AWorldBuilderObjectStage::SyncAll(const FWorldBuilderDocument& Document)
{
	TArray<int32> OldKeys;
	M_Views.GetKeys(OldKeys);
	for (const int32 Key : OldKeys)
	{
		RemoveView(Key);
	}
	for (const FWorldBuilderObject& Object : Document.Objects)
	{
		SyncObject(Object.Key, &Object);
	}
}

void AWorldBuilderObjectStage::SyncObject(const int32 Key, const FWorldBuilderObject* Object)
{
	if (not GetIsValidCatalog() || not GetIsValidTerrain())
	{
		return;
	}
	const FWorldBuilderCatalogEntry* const Entry = Object ? M_Catalog->FindEntry(Object->CatalogId) : nullptr;
	if (not Entry)
	{
		RemoveView(Key);
		return;
	}
	const FWorldBuilderObjectView* const Shown = M_Views.Find(Key);
	if (Shown && Shown->CatalogId != Entry->Id)
	{
		RemoveView(Key);
	}
	FWorldBuilderObjectView& View = M_Views.FindOrAdd(Key);
	if (View.CatalogId != Entry->Id)
	{
		CreateView(View, Entry->Id);
	}
	if (not GetIsValidModels())
	{
		return;
	}
	View.Transform = WorldBuilderPlacement::GetObjectTransform(*M_Terrain, *Entry, *Object);
	const FWorldBuilderObjectModel& Model = M_Models->GetModel(*Entry);
	for (int32 Index = 0; Index < View.Components.Num(); ++Index)
	{
		View.Components[Index]->SetWorldTransform(Model.Parts[Index].Transform * View.Transform);
	}
}

void AWorldBuilderObjectStage::CreateView(FWorldBuilderObjectView& View, const FName CatalogId)
{
	const FWorldBuilderCatalogEntry* const Entry = M_Catalog->FindEntry(CatalogId);
	if (not Entry || not GetIsValidModels())
	{
		return;
	}
	View.CatalogId = CatalogId;
	for (const FWorldBuilderModelPart& Part : M_Models->GetModel(*Entry).Parts)
	{
		View.Components.Add(UWorldBuilderModelLibrary::CreatePartComponent(*this, Part));
	}
}

void AWorldBuilderObjectStage::RemoveView(const int32 Key)
{
	FWorldBuilderObjectView View;
	if (not M_Views.RemoveAndCopyValue(Key, View))
	{
		return;
	}
	for (UMeshComponent* Component : View.Components)
	{
		if (IsValid(Component))
		{
			Component->DestroyComponent();
		}
	}
}

void AWorldBuilderObjectStage::SyncHeights(const FWorldBuilderDocument& Document, const FBox2D& WorldRect)
{
	for (const FWorldBuilderObject& Object : Document.Objects)
	{
		if (WorldRect.IsInsideOrOn(Object.Position))
		{
			SyncObject(Object.Key, &Object);
		}
	}
}

int32 AWorldBuilderObjectStage::PickObject(const FVector& RayStart, const FVector& RayDirection, double& OutDistance) const
{
	int32 Picked = INDEX_NONE;
	OutDistance = TNumericLimits<double>::Max();
	constexpr double RayLength = 500000.0;
	for (const TPair<int32, FWorldBuilderObjectView>& View : M_Views)
	{
		const FBox Bounds = View.Key == GhostKey ? FBox(ForceInit) : GetObjectBounds(View.Value.CatalogId);
		if (not Bounds.IsValid)
		{
			continue;
		}
		const FTransform& Transform = View.Value.Transform;
		const FVector LocalStart = Transform.InverseTransformPosition(RayStart);
		const FVector LocalEnd = Transform.InverseTransformPosition(RayStart + RayDirection * RayLength);
		FVector Hit;
		FVector Normal;
		float Time = 0.f;
		if (not FMath::LineExtentBoxIntersection(Bounds, LocalStart, LocalEnd, FVector::ZeroVector, Hit, Normal, Time))
		{
			continue;
		}
		const double Distance = Time * RayLength;
		if (Distance < OutDistance)
		{
			OutDistance = Distance;
			Picked = View.Key;
		}
	}
	return Picked;
}

FBox AWorldBuilderObjectStage::GetObjectBounds(const FName CatalogId) const
{
	const FWorldBuilderCatalogEntry* const Entry = GetIsValidCatalog() ? M_Catalog->FindEntry(CatalogId) : nullptr;
	return Entry && GetIsValidModels() ? M_Models->GetModel(*Entry).Bounds : FBox(ForceInit);
}

void AWorldBuilderObjectStage::ClearLines()
{
	M_LineTransforms.Reset();
	M_LineColors.Reset();
}

void AWorldBuilderObjectStage::AddLine(const FVector& Start, const FVector& End, const FLinearColor& Color,
                                       const float WidthCm)
{
	const FVector Along = End - Start;
	const double Length = Along.Size();
	if (Length < UE_KINDA_SMALL_NUMBER)
	{
		return;
	}
	const FVector Scale = FVector(Length, WidthCm, WidthCm) / WorldBuilderObjectStagePrivate::LineMeshSize;
	M_LineTransforms.Emplace(Along.ToOrientationQuat(), (Start + End) * 0.5, Scale);
	M_LineColors.Add(Color);
}

FVector AWorldBuilderObjectStage::GetGroundPoint(const FVector2D& Position) const
{
	FVector Point(Position, 0.0);
	Point.Z = M_Terrain->GetGroundZ(Point) + WorldBuilderObjectStagePrivate::LineLiftCm;
	return Point;
}

void AWorldBuilderObjectStage::AddGroundRing(const FVector2D& Center, const float RadiusCm, const FLinearColor& Color,
                                             const float WidthCm)
{
	using namespace WorldBuilderObjectStagePrivate;
	if (not GetIsValidTerrain())
	{
		return;
	}
	const int32 Segments = FMath::Clamp(FMath::CeilToInt32(UE_TWO_PI * RadiusCm / RingSegmentCm), MinRingSegments,
	                                    MaxRingSegments);
	FVector Previous = GetGroundPoint(Center + FVector2D(RadiusCm, 0.0));
	for (int32 Segment = 1; Segment <= Segments; ++Segment)
	{
		const double Angle = UE_DOUBLE_TWO_PI * Segment / Segments;
		const FVector Next = GetGroundPoint(Center + FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * RadiusCm);
		AddLine(Previous, Next, Color, WidthCm);
		Previous = Next;
	}
}

void AWorldBuilderObjectStage::AddObjectFrame(const int32 Key, const FLinearColor& Color, const float WidthCm)
{
	const FWorldBuilderObjectView* const View = M_Views.Find(Key);
	const FBox Bounds = View ? GetObjectBounds(View->CatalogId) : FBox(ForceInit);
	if (not Bounds.IsValid || not GetIsValidTerrain())
	{
		return;
	}
	const FVector2D Corners[] = {
		FVector2D(Bounds.Min.X, Bounds.Min.Y), FVector2D(Bounds.Max.X, Bounds.Min.Y),
		FVector2D(Bounds.Max.X, Bounds.Max.Y), FVector2D(Bounds.Min.X, Bounds.Max.Y)
	};
	constexpr int32 CornerCount = UE_ARRAY_COUNT(Corners);
	for (int32 Corner = 0; Corner < CornerCount; ++Corner)
	{
		const FVector Start = View->Transform.TransformPosition(FVector(Corners[Corner], 0.0));
		const FVector End = View->Transform.TransformPosition(FVector(Corners[(Corner + 1) % CornerCount], 0.0));
		AddLine(GetGroundPoint(FVector2D(Start)), GetGroundPoint(FVector2D(End)), Color, WidthCm);
	}
}

UPrimitiveComponent* AWorldBuilderObjectStage::GetLines() const
{
	return M_Lines;
}

void AWorldBuilderObjectStage::WidenFarLines()
{
	const APlayerController* const Controller = GetWorld()->GetFirstPlayerController();
	if (not IsValid(Controller) || not IsValid(Controller->PlayerCameraManager))
	{
		return;
	}
	const FVector Eye = Controller->PlayerCameraManager->GetCameraLocation();
	for (FTransform& Line : M_LineTransforms)
	{
		const double Distance = FVector::Dist(Eye, Line.GetLocation());
		const double Widening = FMath::Max(1.0, Distance / WorldBuilderObjectStagePrivate::FullWidthDistanceCm);
		Line.SetScale3D(Line.GetScale3D() * FVector(1.0, Widening, Widening));
	}
}

void AWorldBuilderObjectStage::FlushLines()
{
	using namespace WorldBuilderObjectStagePrivate;
	M_Lines->ClearInstances();
	if (M_LineTransforms.IsEmpty())
	{
		return;
	}
	WidenFarLines();
	constexpr bool bReturnIndices = false;
	constexpr bool bWorldSpace = true;
	M_Lines->AddInstances(M_LineTransforms, bReturnIndices, bWorldSpace);
	for (int32 Index = 0; Index < M_LineColors.Num(); ++Index)
	{
		const FLinearColor& Color = M_LineColors[Index];
		const float Data[ColorFloats] = {Color.R, Color.G, Color.B};
		M_Lines->SetCustomData(Index, MakeArrayView(Data, ColorFloats));
	}
	M_Lines->MarkRenderStateDirty();
}
