// Copyright (C) Bas Blokzijl - All rights reserved.

#include "VelbertDeathRoots.h"

#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathField.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathGrowthSubsystem.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathMeshes.h"
#include "VelbertDeathTuning.h"

namespace VelbertDeathRootNumbers
{
	const TCHAR* const Models[UVelbertDeathRoots::NumKinds] = {TEXT("SM_PD_VeinFan_A"), TEXT("SM_PD_VeinFan_B")};
	// The harm ends this far past the middle of a cell of the edge.
	constexpr float HurtHalfCm = PurpleDeath::CellCm;
	constexpr float LeastPastHarmCm = 230.f;
	constexpr float MostPastHarmCm = 400.f;
	// The foot stands inside the skin, so the root comes out of it.
	constexpr float FootMostCm = 90.f;
	constexpr float AsideCm = 90.f;
	constexpr float TurnDegrees = 32.f;
	// Seen from 30 m a root has to be as thick as an arm, some as a leg.
	constexpr float LeastThickness = 1.6f;
	constexpr float MostThickness = 3.2f;
	constexpr float LeastWidth = 1.6f;
	constexpr float MostWidth = 2.6f;
	constexpr float SinkCm = 1.f;
	constexpr float MostPitchDegrees = 30.f;
	constexpr float SecondShare = 0.8f;
	constexpr int32 DataFloats = 2;
	constexpr int32 FadeCm = 7000;
	constexpr int32 CullCm = 9000;
}

UVelbertDeathRoots::UVelbertDeathRoots()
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

const TCHAR* UVelbertDeathRoots::GetModelName(const int32 Kind)
{
	return Kind >= 0 && Kind < NumKinds ? VelbertDeathRootNumbers::Models[Kind] : TEXT("");
}

bool UVelbertDeathRoots::Setup(const FVector& Site, const int32 Kind, const UVelbertDeathTuning& Tuning)
{
	using namespace VelbertDeathRootNumbers;
	UStaticMesh* const Model = Kind >= 0 && Kind < NumKinds ? FPurpleDeathMeshes::Find(GetModelName(Kind)) : nullptr;
	if (not IsValid(Model))
	{
		return false;
	}
	M_Site = Site;
	M_Kind = Kind;
	M_ReachCm = Tuning.ReachCm;
	M_Glow = Tuning.CoverGlow;
	M_ShadeLight = Tuning.CoverShadeLight;
	M_Brightness = Tuning.CoverBrightness;
	(void)SetStaticMesh(Model);
	SetNumCustomDataFloats(DataFloats);
	SetCullDistances(FadeCm, CullCm);
	return true;
}

void UVelbertDeathRoots::Wear(const UPurpleDeathGrowthSubsystem& Growth)
{
	UMaterialInstanceDynamic* const Skin = Growth.GetFieldMaterial(TEXT("M_PD_Detail"));
	if (not IsValid(Skin))
	{
		return;
	}
	if (GetMaterial(0) != Skin)
	{
		Skin->SetScalarParameterValue(TEXT("GlowStrength"), M_Glow);
		Skin->SetScalarParameterValue(TEXT("ShadeLift"), M_ShadeLight);
		Skin->SetScalarParameterValue(TEXT("Lift"), M_Brightness);
		for (int32 Slot = 0; Slot < GetNumMaterials(); ++Slot)
		{
			SetMaterial(Slot, Skin);
		}
	}
	// Until its shaders are prepared the engine would draw it in default grey.
	if (not GetVisibleFlag() && not IsPSOPrecaching())
	{
		SetVisibility(true);
	}
}

void UVelbertDeathRoots::Plant(const UPurpleDeathGrowthSubsystem& Growth)
{
	const FPurpleDeathField& Field = Growth.GetField();
	if (Field.GetIsEmpty() || M_SeenRevision == Field.GetRevision())
	{
		return;
	}
	M_SeenRevision = Field.GetRevision();
	const int32 Span = FMath::CeilToInt32(M_ReachCm / PurpleDeath::CellCm) + 1;
	const FIntPoint Middle(FMath::FloorToInt32(M_Site.X / PurpleDeath::CellCm), FMath::FloorToInt32(M_Site.Y / PurpleDeath::CellCm));
	for (int32 Look = 0; Look < FMath::Square(2 * Span + 1); ++Look)
	{
		const FIntPoint Cell = Middle + FIntPoint(Look % (2 * Span + 1), Look / (2 * Span + 1)) - FIntPoint(Span);
		const FVector2D Centre((Cell.X + 0.5) * PurpleDeath::CellCm, (Cell.Y + 0.5) * PurpleDeath::CellCm);
		if (not M_Planted.Contains(Cell) && GetIsEdge(Field, Centre, Growth.GetGrowthTime()))
		{
			M_Planted.Add(Cell);
			PlantCell(Field, Cell, Centre, Field.GetCell(Field.FindCell(Centre)).Height);
		}
	}
}

bool UVelbertDeathRoots::GetIsEdge(const FPurpleDeathField& Field, const FVector2D& Centre, const float Time) const
{
	const int32 Own = Field.FindCell(Centre);
	if (Own == INDEX_NONE || Field.GetCell(Own).Arrival >= PurpleDeath::Never ||
		Field.GetCell(Own).Terrain != FPurpleDeathField::TerrainOpen)
	{
		return false;
	}
	// When it dies nothing gets anywhere any more; that is no new edge.
	const int32 Source = Field.GetCell(Own).Source;
	if (Source >= Field.GetNumSources() || not Field.GetSource(Source).bIsAlive)
	{
		return false;
	}
	const FVector2D Outward = (Centre - FVector2D(M_Site)).GetSafeNormal();
	const FVector2D Past = Centre + Outward * PurpleDeath::CellCm;
	const int32 Index = Field.FindCell(Past);
	const bool bIsWall = Index != INDEX_NONE && Field.GetCell(Index).Terrain >= FPurpleDeathField::TerrainRefused;
	// The growth stops up to 16 % short of its reach, differently in each direction: only the field knows its real edge.
	return not bIsWall && Field.GetSecondsUntilCovered(Past, Time) >= PurpleDeath::Never;
}

void UVelbertDeathRoots::PlantCell(const FPurpleDeathField& Field, const FIntPoint& Cell, const FVector2D& Centre, const float Height)
{
	using namespace VelbertDeathRootNumbers;
	const FRandomStream Random(int32(MurmurFinalize32(HashCombineFast(uint32(Cell.X), uint32(Cell.Y) * 73856093u))));
	const int32 FirstKind = Random.RandHelper(NumKinds);
	const bool bHasSecond = Random.FRand() < SecondShare;
	if (M_Kind != FirstKind && not bHasSecond)
	{
		return;
	}
	const FRandomStream Mine(int32(MurmurFinalize32(HashCombineFast(uint32(Random.GetInitialSeed()), uint32(M_Kind) + 1u))));
	const FVector2D Outward = (Centre - FVector2D(M_Site)).GetSafeNormal();
	const FVector2D Aside(-Outward.Y, Outward.X);
	const FVector2D Foot = Centre + Outward * Mine.FRandRange(0.f, FootMostCm) + Aside * Mine.FRandRange(-AsideCm, AsideCm);
	// Short ones are common, long ones rare.
	const float PastHarm = FMath::Lerp(LeastPastHarmCm, MostPastHarmCm, FMath::Square(Mine.FRand()));
	const float FootFromSite = float(FVector2D::Distance(Foot, FVector2D(M_Site)));
	const float CentreFromSite = float(FVector2D::Distance(Centre, FVector2D(M_Site)));
	const float Length = FMath::Min(CentreFromSite + HurtHalfCm + PastHarm, FurthestTipCm) - FootFromSite;
	const FBox Model = GetStaticMesh()->GetBoundingBox();
	if (Length <= 0.f || Model.Max.X <= 0.0)
	{
		return;
	}
	const float Yaw = float(FMath::RadiansToDegrees(FMath::Atan2(Outward.Y, Outward.X))) + Mine.FRandRange(-TurnDegrees, TurnDegrees);
	const FVector2D Tip = Foot + FVector2D(FMath::Cos(FMath::DegreesToRadians(Yaw)), FMath::Sin(FMath::DegreesToRadians(Yaw))) * PurpleDeath::CellCm;
	const int32 TipIndex = Field.FindCell(Tip);
	const bool bIsTipKnown = TipIndex != INDEX_NONE && Field.GetCell(TipIndex).Terrain == FPurpleDeathField::TerrainOpen;
	const float Rise = bIsTipKnown ? Field.GetCell(TipIndex).Height - Height : 0.f;
	const float Pitch = FMath::Clamp(FMath::RadiansToDegrees(FMath::Atan2(Rise, PurpleDeath::CellCm)), -MostPitchDegrees, MostPitchDegrees);
	const float Along = float(Length / Model.Max.X);
	const float Thickness = Along * Mine.FRandRange(LeastThickness, MostThickness);
	const FTransform Place(FRotator(Pitch, Yaw, 0.f), FVector(Foot, Height - SinkCm), FVector(Along, Along * Mine.FRandRange(LeastWidth, MostWidth), Thickness));
	const int32 Instance = AddInstance(Place, true);
	(void)SetCustomData(Instance, {float(Cell.X), float(Cell.Y)}, true);
}
