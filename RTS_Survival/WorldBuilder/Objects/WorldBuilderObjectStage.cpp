// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderObjectStage.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderTerrain.h"
#include "WorldBuilderGuideLines.h"
#include "WorldBuilderObjectModel.h"
#include "WorldBuilderPlacement.h"

AWorldBuilderObjectStage::AWorldBuilderObjectStage()
{
	PrimaryActorTick.bCanEverTick = false;
	M_Lines = CreateDefaultSubobject<UWorldBuilderGuideLines>(TEXT("Lines"));
	SetRootComponent(M_Lines);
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
	M_Catalog = &Catalog;
	M_Terrain = &Terrain;
	M_Models = NewObject<UWorldBuilderModelLibrary>(this);
	M_Lines->LoadLook();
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
	M_Lines->ClearLines();
}

void AWorldBuilderObjectStage::AddLine(const FVector& Start, const FVector& End, const FLinearColor& Color,
                                       const float WidthCm)
{
	M_Lines->AddLine(Start, End, Color, WidthCm);
}

void AWorldBuilderObjectStage::AddGroundRing(const FVector2D& Center, const float RadiusCm, const FLinearColor& Color,
                                             const float WidthCm)
{
	if (GetIsValidTerrain())
	{
		M_Lines->AddGroundRing(*M_Terrain, Center, RadiusCm, Color, WidthCm);
	}
}

void AWorldBuilderObjectStage::AddRegion(const FWorldBuilderPoint& Region, const FLinearColor& Color, const float WidthCm)
{
	if (GetIsValidTerrain())
	{
		M_Lines->AddRegion(*M_Terrain, Region, Color, WidthCm);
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
	TArray<FVector2D> Path;
	for (const FVector2D& Corner : Corners)
	{
		Path.Add(FVector2D(View->Transform.TransformPosition(FVector(Corner, 0.0))));
	}
	const FVector2D First = Path[0];
	Path.Add(First);
	M_Lines->AddGroundPath(*M_Terrain, Path, Color, WidthCm);
}

UPrimitiveComponent* AWorldBuilderObjectStage::GetLines() const
{
	return M_Lines;
}

void AWorldBuilderObjectStage::FlushLines()
{
	constexpr bool bWidensFarLines = true;
	M_Lines->FlushLines(bWidensFarLines);
}
