// Copyright (C) 2020-2025 Bas Blokzijl - All rights reserved.

#include "BuildRadiusZoneDecal.h"

#include "Components/DecalComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace BuildRadiusZoneDecalPrivate
{
	// Loaded by path; its folder is in DirectoriesToAlwaysCook (Config/DefaultGame.ini).
	const TCHAR* ZoneMaterialPath =
		TEXT("/Game/RTS_Survival/Materials/RadiusMaterials/BuildRadiusZone/M_BuildRadiusZone.M_BuildRadiusZone");
	const FName CircleCountParameterName = TEXT("CircleCount");
	const FName LineColorParameterName = TEXT("LineColor");
	const FName TintColorParameterName = TEXT("TintColor");

	// Barrier placement (trench, barbed wire) uses a larger radius; a strong blue tells it apart from the cream
	// building zone and stays off the green/red of the placement grid. Kept saturated: the emissive border washes
	// paler blues out to white.
	const FLinearColor BarrierLineColor(0.04f, 0.28f, 1.f);
	const FLinearColor BarrierTintColor(0.08f, 0.32f, 1.f);

	// Room around the outermost circle for the dark halo outside the border line.
	constexpr float BorderMarginCm = 400.f;
	// Ground inside a radius can rise or fall away from the buildings that own the radii.
	constexpr float ProjectionDepthMarginCm = 6000.f;
	// Draws over tank trails, scorch marks and impact decals.
	constexpr int32 ZoneDecalSortOrder = 100;
	// Decals project along their local X axis; pitch it straight down.
	const FRotator ProjectDownRotation(-90.f, 0.f, 0.f);

	FName GetCircleParameterName(const int32 CircleIndex)
	{
		static TArray<FName> CircleParameterNames;
		if (CircleParameterNames.IsEmpty())
		{
			for (int32 Index = 0; Index < BuildRadiusZoneDecalConstants::MaxCircles; ++Index)
			{
				CircleParameterNames.Add(FName(*FString::Printf(TEXT("Circle%d"), Index)));
			}
		}
		return CircleParameterNames[CircleIndex];
	}
}

ABuildRadiusZoneDecal::ABuildRadiusZoneDecal()
{
	PrimaryActorTick.bCanEverTick = false;
	M_DecalComponent = CreateDefaultSubobject<UDecalComponent>(TEXT("ZoneDecal"));
	RootComponent = M_DecalComponent;
	M_DecalComponent->SetRelativeRotation(BuildRadiusZoneDecalPrivate::ProjectDownRotation);
	M_DecalComponent->SortOrder = BuildRadiusZoneDecalPrivate::ZoneDecalSortOrder;
	// The zone is large on screen at any zoom; never fade it out by screen size.
	M_DecalComponent->FadeScreenSize = 0.f;
	M_DecalComponent->SetVisibility(false);
}

void ABuildRadiusZoneDecal::BeginPlay()
{
	Super::BeginPlay();
	BeginPlay_InitZoneMaterial();
}

void ABuildRadiusZoneDecal::BeginPlay_InitZoneMaterial()
{
	if (not GetIsValidDecalComponent())
	{
		return;
	}
	UMaterialInterface* ZoneMaterial = LoadObject<UMaterialInterface>(nullptr,
	                                                                  BuildRadiusZoneDecalPrivate::ZoneMaterialPath);
	if (not IsValid(ZoneMaterial))
	{
		RTSFunctionLibrary::ReportError(FString("Failed to load the build radius zone material in "
				"ABuildRadiusZoneDecal::BeginPlay_InitZoneMaterial\nPath: ")
			+ BuildRadiusZoneDecalPrivate::ZoneMaterialPath);
		return;
	}
	M_ZoneMaterial = UMaterialInstanceDynamic::Create(ZoneMaterial, this);
	M_DecalComponent->SetDecalMaterial(M_ZoneMaterial);
	// Nothing is set on the MID yet, so these are the material's defaults.
	M_ZoneMaterial->GetVectorParameterValue(FHashedMaterialParameterInfo(
		                                        BuildRadiusZoneDecalPrivate::LineColorParameterName), M_RegularLineColor);
	M_ZoneMaterial->GetVectorParameterValue(FHashedMaterialParameterInfo(
		                                        BuildRadiusZoneDecalPrivate::TintColorParameterName), M_RegularTintColor);
}

void ABuildRadiusZoneDecal::ShowZone(const TArray<FBuildRadiusZoneCircle>& Circles,
                                     const EBuildRadiusZoneStyle ZoneStyle)
{
	if (Circles.IsEmpty())
	{
		HideZone();
		return;
	}
	if (not GetIsValidDecalComponent() || not GetIsValidZoneMaterial())
	{
		return;
	}
	FitDecalBoxAroundCircles(Circles);
	PushCirclesToMaterial(Circles);
	PushZoneStyleColorsToMaterial(ZoneStyle);
	M_DecalComponent->SetVisibility(true);
}

void ABuildRadiusZoneDecal::HideZone()
{
	if (not GetIsValidDecalComponent())
	{
		return;
	}
	M_DecalComponent->SetVisibility(false);
}

void ABuildRadiusZoneDecal::FitDecalBoxAroundCircles(const TArray<FBuildRadiusZoneCircle>& Circles) const
{
	FBox2D CircleBounds(ForceInit);
	float LowestGround = TNumericLimits<float>::Max();
	float HighestGround = TNumericLimits<float>::Lowest();
	for (const FBuildRadiusZoneCircle& Circle : Circles)
	{
		const FVector2D RadiusExtent(Circle.Radius, Circle.Radius);
		CircleBounds += Circle.Center - RadiusExtent;
		CircleBounds += Circle.Center + RadiusExtent;
		LowestGround = FMath::Min(LowestGround, Circle.GroundHeight);
		HighestGround = FMath::Max(HighestGround, Circle.GroundHeight);
	}
	const FVector2D BoundsCenter = CircleBounds.GetCenter();
	const FVector2D BoundsHalfSize = CircleBounds.GetExtent();
	const float HalfDepth = (HighestGround - LowestGround) * 0.5f
		+ BuildRadiusZoneDecalPrivate::ProjectionDepthMarginCm;

	// Projecting down, decal local Y runs along world Y and local Z along world X.
	M_DecalComponent->DecalSize = FVector(HalfDepth,
	                                      BoundsHalfSize.Y + BuildRadiusZoneDecalPrivate::BorderMarginCm,
	                                      BoundsHalfSize.X + BuildRadiusZoneDecalPrivate::BorderMarginCm);
	M_DecalComponent->SetWorldLocationAndRotation(
		FVector(BoundsCenter.X, BoundsCenter.Y, (HighestGround + LowestGround) * 0.5f),
		BuildRadiusZoneDecalPrivate::ProjectDownRotation);
	M_DecalComponent->MarkRenderStateDirty();
}

void ABuildRadiusZoneDecal::PushCirclesToMaterial(const TArray<FBuildRadiusZoneCircle>& Circles) const
{
	const int32 CircleCount = FMath::Min(Circles.Num(), BuildRadiusZoneDecalConstants::MaxCircles);
	if (Circles.Num() > BuildRadiusZoneDecalConstants::MaxCircles)
	{
		RTSFunctionLibrary::ReportError(FString::Printf(
			TEXT("ABuildRadiusZoneDecal::PushCirclesToMaterial got %d build radii; the zone material draws %d."),
			Circles.Num(), BuildRadiusZoneDecalConstants::MaxCircles));
	}
	for (int32 CircleIndex = 0; CircleIndex < CircleCount; ++CircleIndex)
	{
		const FBuildRadiusZoneCircle& Circle = Circles[CircleIndex];
		M_ZoneMaterial->SetVectorParameterValue(BuildRadiusZoneDecalPrivate::GetCircleParameterName(CircleIndex),
		                                        FLinearColor(Circle.Center.X, Circle.Center.Y, Circle.Radius, 0.f));
	}
	M_ZoneMaterial->SetScalarParameterValue(BuildRadiusZoneDecalPrivate::CircleCountParameterName, CircleCount);
}

void ABuildRadiusZoneDecal::PushZoneStyleColorsToMaterial(const EBuildRadiusZoneStyle ZoneStyle) const
{
	const bool bIsBarrierStyle = ZoneStyle == EBuildRadiusZoneStyle::Barrier;
	M_ZoneMaterial->SetVectorParameterValue(BuildRadiusZoneDecalPrivate::LineColorParameterName,
	                                        bIsBarrierStyle
		                                        ? BuildRadiusZoneDecalPrivate::BarrierLineColor
		                                        : M_RegularLineColor);
	M_ZoneMaterial->SetVectorParameterValue(BuildRadiusZoneDecalPrivate::TintColorParameterName,
	                                        bIsBarrierStyle
		                                        ? BuildRadiusZoneDecalPrivate::BarrierTintColor
		                                        : M_RegularTintColor);
}

bool ABuildRadiusZoneDecal::GetIsValidDecalComponent() const
{
	if (IsValid(M_DecalComponent))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, "M_DecalComponent", "GetIsValidDecalComponent", this);
	return false;
}

bool ABuildRadiusZoneDecal::GetIsValidZoneMaterial() const
{
	if (IsValid(M_ZoneMaterial))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, "M_ZoneMaterial", "GetIsValidZoneMaterial", this);
	return false;
}
