// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderGroundOverlay.h"

#include "Components/DecalComponent.h"
#include "Engine/Texture2D.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderPathing.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderBrush.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderTerrain.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderTerrainTextures.h"

namespace WorldBuilderGroundOverlayPrivate
{
	const TCHAR* const MaterialPath = TEXT("/Game/RTS_Survival/WorldBuilder/Materials/M_WB_Overlay.M_WB_Overlay");
	// Room above the highest and below the lowest ground.
	constexpr double BoxMarginCm = 500.0;
	// Over the decals that the player placed.
	constexpr int32 SortOrder = 100000;

	constexpr float LowestCm = FWorldBuilderTerrainData::MinHeightCm;
	constexpr float HeightRangeCm = FWorldBuilderTerrainData::MaxHeightCm - FWorldBuilderTerrainData::MinHeightCm;

	/** Height as 16 bits in two channels; the material puts them together again. */
	void PackHeight(const float HeightCm, FColor& OutPixel)
	{
		constexpr int32 BitsOfByte = 8;
		const float Share = FMath::Clamp((HeightCm - LowestCm) / HeightRangeCm, 0.f, 1.f);
		const uint16 Packed = static_cast<uint16>(FMath::RoundToInt32(Share * MAX_uint16));
		OutPixel.R = static_cast<uint8>(Packed >> BitsOfByte);
		OutPixel.G = static_cast<uint8>(Packed & MAX_uint8);
	}

	/** @return World height of the terrain's zero level. */
	double GetZeroLevel(const UWorldBuilderTerrain& Terrain)
	{
		return Terrain.VertexToWorld(FVector2D::ZeroVector).Z - Terrain.GetData().GetHeight(0, 0);
	}
}

void FWorldBuilderGroundOverlay::Begin(AActor& Owner, const UWorldBuilderTerrain& Terrain)
{
	*this = FWorldBuilderGroundOverlay();
	M_Owner = &Owner;
	M_Terrain = &Terrain;
}

void FWorldBuilderGroundOverlay::SetGridSize(const double SizeCm)
{
	M_GridSizeCm = SizeCm;
	Refresh();
}

void FWorldBuilderGroundOverlay::ShowPathing(const FWorldBuilderPathingMap& Pathing)
{
	bM_ShowsPathing = true;
	MakeTexture();
	if (Pathing.Ground.Num() != M_Pixels.Num())
	{
		HidePathing();
		return;
	}
	for (int32 Index = 0; Index < M_Pixels.Num(); ++Index)
	{
		M_Pixels[Index].B = Pathing.Ground[Index] == EWorldBuilderPathing::Blocked ? MAX_uint8 : 0;
		M_Pixels[Index].A = Pathing.Ground[Index] == EWorldBuilderPathing::CutOff ? MAX_uint8 : 0;
	}
	Upload(FIntRect(FIntPoint::ZeroValue, Pathing.VertexCount));
	Refresh();
}

void FWorldBuilderGroundOverlay::HidePathing()
{
	bM_ShowsPathing = false;
	Refresh();
}

void FWorldBuilderGroundOverlay::SetIsSuspended(const bool bIsSuspended)
{
	if (bM_IsSuspended == bIsSuspended)
	{
		return;
	}
	bM_IsSuspended = bIsSuspended;
	Refresh();
}

bool FWorldBuilderGroundOverlay::GetIsShown() const
{
	return M_Decal.IsValid() && M_Decal->IsVisible();
}

FColor FWorldBuilderGroundOverlay::GetPixel(const int32 X, const int32 Y) const
{
	const int32 Index = M_Terrain.IsValid() ? M_Terrain->GetData().GetClampedVertexIndex(X, Y) : INDEX_NONE;
	return M_Pixels.IsValidIndex(Index) ? M_Pixels[Index] : FColor(0, 0, 0, 0);
}

void FWorldBuilderGroundOverlay::Refresh()
{
	if (GetHasContent())
	{
		MakeTexture();
		SyncHeights(M_OldHeights);
		SendLook();
	}
	if (M_Decal.IsValid())
	{
		M_Decal->SetVisibility(GetHasContent() && not bM_IsSuspended);
	}
}

void FWorldBuilderGroundOverlay::MakeTexture()
{
	using namespace WorldBuilderGroundOverlayPrivate;
	if (M_Decal.IsValid() || not M_Owner.IsValid() || not M_Terrain.IsValid())
	{
		return;
	}
	const FWorldBuilderTerrainData& Data = M_Terrain->GetData();
	M_Pixels.Init(FColor(0, 0, 0, 0), Data.GetHeights().Num());
	WriteHeights(Data.GetVertexRect());
	M_OldHeights = FIntRect();

	UDecalComponent* const Decal = NewObject<UDecalComponent>(M_Owner.Get(), NAME_None, RF_Transient);
	Decal->SetMobility(EComponentMobility::Movable);
	M_Owner->AddInstanceComponent(Decal);
	const FBox Ground = M_Terrain->GetWorldBounds();
	const FVector Middle(FVector2D(Ground.GetCenter()), GetZeroLevel(*M_Terrain) + LowestCm + HeightRangeCm * 0.5);
	const FVector Half = Ground.GetExtent();
	constexpr double LooksDown = -90.0;
	Decal->SetWorldLocationAndRotation(Middle, FRotator(LooksDown, 0.0, 0.0));
	Decal->DecalSize = FVector(HeightRangeCm * 0.5 + BoxMarginCm, Half.Y, Half.X);
	Decal->SetSortOrder(SortOrder);
	// A small share of the screen is no reason to leave the grid out.
	Decal->SetFadeScreenSize(0.f);
	M_Decal = Decal;

	UMaterialInterface* const Look = LoadObject<UMaterialInterface>(nullptr, MaterialPath);
	if (not IsValid(Look))
	{
		RTSFunctionLibrary::ReportError(FString(TEXT("World builder: no material for the grid and the pathing: ")) + MaterialPath);
		return;
	}
	UMaterialInstanceDynamic* const Material = UMaterialInstanceDynamic::Create(Look, Decal);
	UTexture2D* const Texture = WorldBuilderTerrainTextures::CreateTexture(Decal, {M_Pixels});
	Material->SetTextureParameterValue(TEXT("Ground"), Texture);
	Decal->SetDecalMaterial(Material);
	Decal->RegisterComponent();
	M_Material = Material;
	M_Texture = Texture;
}

void FWorldBuilderGroundOverlay::SendLook() const
{
	using namespace WorldBuilderGroundOverlayPrivate;
	if (not M_Material.IsValid() || not M_Terrain.IsValid())
	{
		return;
	}
	const FVector First = M_Terrain->VertexToWorld(FVector2D::ZeroVector);
	const FIntPoint Count = M_Terrain->GetData().GetVertexCount();
	M_Material->SetVectorParameterValue(TEXT("Map"), FLinearColor(static_cast<float>(First.X), static_cast<float>(First.Y),
	                                                             M_Terrain->GetQuadSizeCm(), static_cast<float>(Count.X)));
	M_Material->SetVectorParameterValue(TEXT("Heights"), FLinearColor(
		static_cast<float>(GetZeroLevel(*M_Terrain)) + LowestCm, HeightRangeCm, 0.f, 0.f));
	M_Material->SetScalarParameterValue(TEXT("GridSize"), static_cast<float>(M_GridSizeCm));
	M_Material->SetScalarParameterValue(TEXT("Pathing"), bM_ShowsPathing ? 1.f : 0.f);
}

void FWorldBuilderGroundOverlay::SyncHeights(const FIntRect& ChangedVertices)
{
	if (ChangedVertices.Area() <= 0 || not M_Decal.IsValid())
	{
		return;
	}
	if (not GetHasContent())
	{
		M_OldHeights = WorldBuilderBrush::UnionRects(M_OldHeights, ChangedVertices);
		return;
	}
	M_OldHeights = FIntRect();
	FIntRect Rect = ChangedVertices;
	Rect.Clip(M_Terrain.IsValid() ? M_Terrain->GetData().GetVertexRect() : FIntRect());
	WriteHeights(Rect);
	Upload(Rect);
}

void FWorldBuilderGroundOverlay::WriteHeights(const FIntRect& Vertices)
{
	if (not M_Terrain.IsValid())
	{
		return;
	}
	const FWorldBuilderTerrainData& Data = M_Terrain->GetData();
	for (int32 Y = Vertices.Min.Y; Y < Vertices.Max.Y; ++Y)
	{
		for (int32 X = Vertices.Min.X; X < Vertices.Max.X; ++X)
		{
			const int32 Index = Data.GetVertexIndex(X, Y);
			WorldBuilderGroundOverlayPrivate::PackHeight(Data.GetHeights()[Index], M_Pixels[Index]);
		}
	}
}

void FWorldBuilderGroundOverlay::Upload(const FIntRect& Vertices) const
{
	if (not M_Texture.IsValid() || Vertices.Area() <= 0)
	{
		return;
	}
	const FIntPoint Size = Vertices.Size();
	const int32 Stride = M_Terrain->GetData().GetVertexCount().X;
	// The render thread reads both later and hands them back to the cleanup function.
	FColor* const Pixels = new FColor[Size.X * Size.Y];
	for (int32 Row = 0; Row < Size.Y; ++Row)
	{
		const FColor* const From = &M_Pixels[(Vertices.Min.Y + Row) * Stride + Vertices.Min.X];
		FMemory::Memcpy(Pixels + Row * Size.X, From, Size.X * sizeof(FColor));
	}
	constexpr int32 LargestMip = 0;
	constexpr uint32 OneRegion = 1;
	const FUpdateTextureRegion2D* const Region =
		new FUpdateTextureRegion2D(Vertices.Min.X, Vertices.Min.Y, 0, 0, Size.X, Size.Y);
	M_Texture->UpdateTextureRegions(LargestMip, OneRegion, Region, Size.X * sizeof(FColor), sizeof(FColor),
	                                reinterpret_cast<uint8*>(Pixels), [](uint8* SourceData, const FUpdateTextureRegion2D* Regions)
	{
		delete[] reinterpret_cast<FColor*>(SourceData);
		delete Regions;
	});
}
