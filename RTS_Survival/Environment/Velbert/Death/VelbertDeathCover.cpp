// Copyright (C) Bas Blokzijl - All rights reserved.

#include "VelbertDeathCover.h"

#include "CollisionQueryParams.h"
#include "Engine/HitResult.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "TextureResource.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathField.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathGrowthSubsystem.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathMeshes.h"
#include "VelbertDeathCoverShape.h"
#include "VelbertDeathRoots.h"
#include "VelbertDeathTuning.h"

namespace VelbertDeathCoverNumbers
{
	// The tile of the growth: 16 m, a point every 50 cm, so the 2 m cells end on points.
	constexpr float TileCm = 1600.f;
	constexpr int32 TilesPerSide = 3;
	constexpr float HalfSideCm = TileCm * TilesPerSide / 2.f;
	// The points of the landscape lie 1 m apart.
	constexpr float GroundStepCm = 100.f;
	constexpr int32 GroundPoints = int32(TileCm * TilesPerSide / GroundStepCm) + 1;
	constexpr float TraceUpCm = 1500.f;
	constexpr float TraceDownCm = 3000.f;
	// Damage is soft over one cell, so it starts half a cell outside the covered ones.
	constexpr float HurtHalfCm = PurpleDeath::CellCm;
	constexpr int32 LookCells = 2;
	// The last skin sinks away in 1.8 s.
	constexpr float SpentSeconds = 5.f;
	// The ground of the sites is nearly flat: a rut of 12 cm is a hollow, 50 cm over 4 m is a hill.
	constexpr int32 AroundPoints = 4;
	constexpr float HollowCm = 12.f;
	constexpr float HillCm = 50.f;
	constexpr float HillRunCm = 400.f;
}

const TCHAR* const UVelbertDeathCover::TileName = TEXT("SM_PD_GroundTile");

UVelbertDeathCover::UVelbertDeathCover()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetCanEverAffectNavigation(false);
	SetCastShadow(false);
	bReceivesDecals = false;
	bAffectDistanceFieldLighting = false;
	SetUsingAbsoluteLocation(true);
	SetUsingAbsoluteRotation(true);
	SetUsingAbsoluteScale(true);
	SetVisibleFlag(false);
}

bool UVelbertDeathCover::Setup(const FVector& Site, const int32 Number, const UVelbertDeathTuning& Tuning)
{
	using namespace VelbertDeathCoverNumbers;
	UStaticMesh* const Tile = FPurpleDeathMeshes::Find(TileName);
	UMaterialInterface* const Skin = Tuning.CoverMaterial;
	if (not IsValid(Tile) || not IsValid(Skin))
	{
		return false;
	}
	M_Site = Site;
	const float Seed = 11.f * Number;
	const FVector2D FirstCell(FMath::FloorToDouble(Site.X / PurpleDeath::CellCm), FMath::FloorToDouble(Site.Y / PurpleDeath::CellCm));
	M_Corner = FirstCell * PurpleDeath::CellCm - FVector2D(HalfSideCm);
	M_Heights.Reset(GroundPoints * GroundPoints);
	(void)SetStaticMesh(Tile);
	M_Skin = UMaterialInstanceDynamic::Create(Skin, this);
	SetMaterial(0, M_Skin);
	M_Skin->SetScalarParameterValue(TEXT("GlowStrength"), Tuning.CoverGlow);
	M_Skin->SetScalarParameterValue(TEXT("ShadeLift"), Tuning.CoverShadeLight);
	M_Skin->SetScalarParameterValue(TEXT("Lift"), Tuning.CoverBrightness);
	M_Skin->SetVectorParameterValue(TEXT("Nest"), FLinearColor(float(Site.X), float(Site.Y), Seed, MostRadiusCm));
	M_Skin->SetVectorParameterValue(TEXT("GroundMin"),
	                                FLinearColor(float(M_Corner.X), float(M_Corner.Y), GroundStepCm, float(GroundPoints)));
	return true;
}

float UVelbertDeathCover::MeasureHeight(const FVector2D& Location) const
{
	using namespace VelbertDeathCoverNumbers;
	TArray<FHitResult> Hits;
	const FVector Middle(Location.X, Location.Y, M_Site.Z);
	const FCollisionQueryParams Query(SCENE_QUERY_STAT(VelbertDeathCover), false);
	(void)GetWorld()->LineTraceMultiByObjectType(Hits, Middle + FVector(0.f, 0.f, TraceUpCm),
	                                             Middle - FVector(0.f, 0.f, TraceDownCm),
	                                             FCollisionObjectQueryParams(ECC_WorldStatic), Query);
	// The lowest one is the ground; what stands on it sticks out of the skin.
	float Lowest = MAX_flt;
	for (const FHitResult& Hit : Hits)
	{
		Lowest = FMath::Min(Lowest, float(Hit.ImpactPoint.Z));
	}
	return Hits.IsEmpty() ? float(M_Site.Z) : Lowest;
}

bool UVelbertDeathCover::MeasureGround(const int32 MaxPoints)
{
	using namespace VelbertDeathCoverNumbers;
	constexpr int32 NumPoints = GroundPoints * GroundPoints;
	if (M_Heights.Num() >= NumPoints)
	{
		return true;
	}
	// Never add to MaxPoints: it may be MAX_int32.
	const int32 End = M_Heights.Num() + FMath::Clamp(MaxPoints, 0, NumPoints - M_Heights.Num());
	while (M_Heights.Num() < End)
	{
		const int32 Point = M_Heights.Num();
		M_Heights.Add(MeasureHeight(M_Corner + FVector2D(Point % GroundPoints, Point / GroundPoints) * GroundStepCm));
	}
	if (End < NumPoints)
	{
		return false;
	}
	MakeHeightTexture();
	LayTiles();
	return true;
}

float UVelbertDeathCover::GetEdgeReach(const int32 Point) const
{
	using namespace VelbertDeathCoverNumbers;
	const FIntPoint At(Point % GroundPoints, Point / GroundPoints);
	const auto HeightAt = [this](const FIntPoint& Where)
	{
		const FIntPoint Inside(FMath::Clamp(Where.X, 0, GroundPoints - 1), FMath::Clamp(Where.Y, 0, GroundPoints - 1));
		return M_Heights[Inside.Y * GroundPoints + Inside.X];
	};
	constexpr int32 Side = 2 * AroundPoints + 1;
	float Sum = 0.f;
	for (int32 Look = 0; Look < Side * Side; ++Look)
	{
		Sum += HeightAt(At + FIntPoint(Look % Side, Look / Side) - FIntPoint(AroundPoints));
	}
	const FVector2D Location = M_Corner + FVector2D(At) * GroundStepCm;
	const FVector2D Inward = (FVector2D(M_Site) - Location).GetSafeNormal() * (HillRunCm / GroundStepCm);
	const float Hollow = Sum / (Side * Side) - M_Heights[Point];
	const float Climb = M_Heights[Point] - HeightAt(At + FIntPoint(FMath::RoundToInt32(Inward.X), FMath::RoundToInt32(Inward.Y)));
	return FMath::Clamp(0.5f + 0.5f * Hollow / HollowCm - 0.5f * Climb / HillCm, 0.f, 1.f);
}

void UVelbertDeathCover::MakeHeightTexture()
{
	using namespace VelbertDeathCoverNumbers;
	M_HeightTexture = UTexture2D::CreateTransient(GroundPoints, GroundPoints, PF_A32B32G32R32F);
	if (not IsValid(M_HeightTexture))
	{
		return;
	}
	M_HeightTexture->SRGB = false;
	M_HeightTexture->Filter = TF_Nearest;
	M_HeightTexture->NeverStream = true;
	// Red the height, green the reach of the edge plus 1, so that the shader can tell it from an empty texture.
	TArray<FVector4f> Pixels;
	Pixels.Reserve(M_Heights.Num());
	for (int32 Point = 0; Point < M_Heights.Num(); ++Point)
	{
		Pixels.Emplace(M_Heights[Point], 1.f + GetEdgeReach(Point), 0.f, 0.f);
	}
	FTexture2DMipMap& Mip = M_HeightTexture->GetPlatformData()->Mips[0];
	void* const Data = Mip.BulkData.Lock(LOCK_READ_WRITE);
	FMemory::Memcpy(Data, Pixels.GetData(), Pixels.Num() * sizeof(FVector4f));
	Mip.BulkData.Unlock();
	M_HeightTexture->UpdateResource();
	M_Skin->SetTextureParameterValue(TEXT("GroundHeights"), M_HeightTexture);
}

void UVelbertDeathCover::LayTiles()
{
	using namespace VelbertDeathCoverNumbers;
	for (int32 Tile = 0; Tile < TilesPerSide * TilesPerSide; ++Tile)
	{
		const FVector2D Corner = M_Corner + FVector2D(Tile % TilesPerSide, Tile / TilesPerSide) * TileCm;
		// The material sets the height; this one only keeps the bounds near the ground.
		(void)AddInstance(FTransform(FVector(Corner.X, Corner.Y, M_Site.Z)), true);
	}
}

void UVelbertDeathCover::SetOpenTime(const float OpenTime)
{
	if (IsValid(M_Skin))
	{
		M_Skin->SetScalarParameterValue(TEXT("OpenTime"), OpenTime);
	}
}

void UVelbertDeathCover::MakeRoots(const UVelbertDeathTuning& Tuning)
{
	for (int32 Kind = 0; Kind < UVelbertDeathRoots::NumKinds; ++Kind)
	{
		UVelbertDeathRoots* const Roots = NewObject<UVelbertDeathRoots>(GetOwner(), NAME_None, RF_Transient);
		if (Roots->Setup(M_Site, Kind, Tuning))
		{
			Roots->SetupAttachment(this);
			Roots->RegisterComponent();
			M_Roots.Add(Roots);
		}
	}
}

void UVelbertDeathCover::OnComponentDestroyed(const bool bDestroyingHierarchy)
{
	for (UVelbertDeathRoots* const Roots : M_Roots)
	{
		if (IsValid(Roots))
		{
			Roots->DestroyComponent();
		}
	}
	M_Roots.Reset();
	Super::OnComponentDestroyed(bDestroyingHierarchy);
}

void UVelbertDeathCover::PlantRoots(const UPurpleDeathGrowthSubsystem& Growth)
{
	for (UVelbertDeathRoots* const Roots : M_Roots)
	{
		Roots->Plant(Growth);
	}
}

bool UVelbertDeathCover::GetIsOver(const FPurpleDeathSource& Source) const
{
	const double Furthest = FVector2D::Distance(FVector2D(Source.Location), FVector2D(M_Site)) + Source.ReachCm + PurpleDeath::CellCm;
	return Furthest <= MostRadiusCm;
}

void UVelbertDeathCover::Follow(const UMaterialInstanceDynamic& Skin, const UPurpleDeathGrowthSubsystem& Growth)
{
	const FName FieldName(TEXT("Field")), FieldMinName(TEXT("FieldMin")), TimeOffsetName(TEXT("TimeOffset"));
	UTexture* Field = nullptr;
	FLinearColor FieldMin = FLinearColor::Black;
	float TimeOffset = 0.f;
	const bool bIsReady = IsValid(M_Skin) && IsValid(M_HeightTexture) && Skin.GetTextureParameterValue(FieldName, Field) &&
		IsValid(Field) && Skin.GetVectorParameterValue(FieldMinName, FieldMin) &&
		Skin.GetScalarParameterValue(TimeOffsetName, TimeOffset);
	if (not bIsReady)
	{
		return;
	}
	M_Skin->SetTextureParameterValue(FieldName, Field);
	M_Skin->SetVectorParameterValue(FieldMinName, FieldMin);
	M_Skin->SetScalarParameterValue(TimeOffsetName, TimeOffset);
	bM_IsReady = true;
	for (UVelbertDeathRoots* const Roots : M_Roots)
	{
		Roots->Wear(Growth);
	}
}

bool UVelbertDeathCover::GetIsSpent(const bool bIsLive)
{
	const float Now = GetWorld()->GetTimeSeconds();
	M_LastLive = bIsLive ? Now : M_LastLive;
	return Now - M_LastLive > VelbertDeathCoverNumbers::SpentSeconds;
}

float UVelbertDeathCover::GetShownAt(const FPurpleDeathField& Field, const FVector2D& Location, const float Time,
                                     const float Edge) const
{
	using namespace VelbertDeathCoverNumbers;
	VelbertDeathCoverShape::FVelbertCoverShape Shape;
	Shape.LookAt(Edge, Edge, Edge);
	const float FromSite = float(FVector2D::Distance(Location, FVector2D(M_Site)));
	const FIntPoint Own(FMath::FloorToInt32(Location.X / PurpleDeath::CellCm), FMath::FloorToInt32(Location.Y / PurpleDeath::CellCm));
	float Best = 0.f;
	for (int32 Look = 0; Look < FMath::Square(2 * LookCells + 1); ++Look)
	{
		const FIntPoint Cell = Own + FIntPoint(Look % (2 * LookCells + 1), Look / (2 * LookCells + 1)) - FIntPoint(LookCells);
		const FVector2D Centre((Cell.X + 0.5) * PurpleDeath::CellCm, (Cell.Y + 0.5) * PurpleDeath::CellCm);
		const int32 Index = Field.FindCell(Centre);
		if (Index == INDEX_NONE)
		{
			continue;
		}
		const double PastX = FMath::Max(FMath::Abs(Location.X - Centre.X) - HurtHalfCm, 0.0);
		const double PastY = FMath::Max(FMath::Abs(Location.Y - Centre.Y) - HurtHalfCm, 0.0);
		const float Cover = Shape.CellCover(Field.GetCell(Index).Arrival, Field.GetCell(Index).Leave, Time);
		Best = FMath::Max(Best, Shape.Shown(Cover, float(FMath::Sqrt(PastX * PastX + PastY * PastY)), FromSite,
		                                    MostRadiusCm));
	}
	return Best;
}
