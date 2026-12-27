// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderObjectStage.h"

#include "Components/DecalComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderTerrain.h"
#include "WorldBuilderDoodads.h"
#include "WorldBuilderGuideLines.h"
#include "WorldBuilderObjectModel.h"
#include "WorldBuilderPlacement.h"

namespace WorldBuilderObjectStagePrivate
{
	/** What a ray has met so far. */
	struct FPick
	{
		int32 Key = INDEX_NONE;
		double Distance = TNumericLimits<double>::Max();
		bool bIsDecal = false;

		/** @return Whether the other one is the better answer: things before decals, near things first, top decal first. */
		bool GetLosesTo(const FPick& Other) const
		{
			if (Key == INDEX_NONE || bIsDecal != Other.bIsDecal)
			{
				return Key == INDEX_NONE || bIsDecal;
			}
			return bIsDecal ? Other.Key > Key : Other.Distance < Distance;
		}
	};

	uint8 GetPaletteBit(const EWorldBuilderPalette Palette)
	{
		return static_cast<uint8>(1u << static_cast<uint32>(Palette));
	}
}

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
		CreateView(View, Entry->Id, Key);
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

void AWorldBuilderObjectStage::CreateView(FWorldBuilderObjectView& View, const FName CatalogId, const int32 Key)
{
	const FWorldBuilderCatalogEntry* const Entry = M_Catalog->FindEntry(CatalogId);
	if (not Entry || not GetIsValidModels())
	{
		return;
	}
	View.CatalogId = CatalogId;
	View.bIsDecal = Entry->Doodad.GetIsDecal();
	View.PaletteBit = WorldBuilderObjectStagePrivate::GetPaletteBit(Entry->GetPalette());
	for (const FWorldBuilderModelPart& Part : M_Models->GetModel(*Entry).Parts)
	{
		USceneComponent* const Component = UWorldBuilderModelLibrary::CreatePartComponent(*this, Part);
		View.Components.Add(Component);
		if (UDecalComponent* const Decal = Cast<UDecalComponent>(Component))
		{
			Decal->SetSortOrder(WorldBuilderDoodads::GetSortOrder(Key));
		}
	}
	ShowOrHide(Key, View);
}

bool AWorldBuilderObjectStage::GetIsHidden(const int32 Key, const FWorldBuilderObjectView& View) const
{
	return Key != GhostKey && (M_HiddenPalettes & View.PaletteBit) != 0;
}

void AWorldBuilderObjectStage::ShowOrHide(const int32 Key, const FWorldBuilderObjectView& View) const
{
	const bool bIsHidden = GetIsHidden(Key, View);
	for (USceneComponent* const Component : View.Components)
	{
		if (IsValid(Component))
		{
			Component->SetHiddenInGame(bIsHidden);
		}
	}
}

void AWorldBuilderObjectStage::SetIsPaletteShown(const EWorldBuilderPalette Palette, const bool bIsShown)
{
	const uint8 Bit = WorldBuilderObjectStagePrivate::GetPaletteBit(Palette);
	const bool bWasShown = (M_HiddenPalettes & Bit) == 0;
	if (bWasShown == bIsShown)
	{
		return;
	}
	M_HiddenPalettes ^= Bit;
	for (const TPair<int32, FWorldBuilderObjectView>& View : M_Views)
	{
		if (View.Value.PaletteBit == Bit)
		{
			ShowOrHide(View.Key, View.Value);
		}
	}
}

int32 AWorldBuilderObjectStage::GetShownCount() const
{
	int32 Count = 0;
	for (const TPair<int32, FWorldBuilderObjectView>& View : M_Views)
	{
		Count += View.Key != GhostKey && not GetIsHidden(View.Key, View.Value) ? 1 : 0;
	}
	return Count;
}

void AWorldBuilderObjectStage::RemoveView(const int32 Key)
{
	FWorldBuilderObjectView View;
	if (not M_Views.RemoveAndCopyValue(Key, View))
	{
		return;
	}
	for (USceneComponent* Component : View.Components)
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
		const FWorldBuilderCatalogEntry* const Entry = GetIsValidCatalog() ? M_Catalog->FindEntry(Object.CatalogId) : nullptr;
		// One that leans with the slope also feels the ground beside it.
		const double Reach = Entry ? WorldBuilderPlacement::GetSlopeReachCm(*Entry, Object) : 0.0;
		if (WorldRect.ExpandBy(Reach).IsInsideOrOn(Object.Position))
		{
			SyncObject(Object.Key, &Object);
		}
	}
}

int32 AWorldBuilderObjectStage::PickObject(const FVector& RayStart, const FVector& RayDirection, double& OutDistance) const
{
	using namespace WorldBuilderObjectStagePrivate;
	FPick Best;
	constexpr double RayLength = 500000.0;
	for (const TPair<int32, FWorldBuilderObjectView>& View : M_Views)
	{
		const bool bCannotPick = View.Key == GhostKey || GetIsHidden(View.Key, View.Value);
		const FBox Bounds = bCannotPick ? FBox(ForceInit) : GetObjectBounds(View.Value.CatalogId);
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
		const FPick Pick = {View.Key, Time * RayLength, View.Value.bIsDecal};
		Best = Best.GetLosesTo(Pick) ? Pick : Best;
	}
	OutDistance = Best.Distance;
	return Best.Key;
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

void AWorldBuilderObjectStage::AddGroundPath(const TArray<FVector2D>& Points, const FLinearColor& Color, const float WidthCm)
{
	if (GetIsValidTerrain())
	{
		M_Lines->AddGroundPath(*M_Terrain, Points, Color, WidthCm);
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
