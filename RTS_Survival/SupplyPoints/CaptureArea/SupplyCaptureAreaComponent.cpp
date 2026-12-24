// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/SupplyPoints/CaptureArea/SupplyCaptureAreaComponent.h"

#include "Materials/MaterialInstanceDynamic.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace SupplyCaptureAreaPrivate
{
	// Loaded by path; its folder is in DirectoriesToAlwaysCook (Config/DefaultGame.ini).
	const TCHAR* const AreaMaterialPath =
		TEXT("/Game/RTS_Survival/Materials/RadiusMaterials/CaptureArea/M_CaptureArea.M_CaptureArea");
	const FName CenterParameterName(TEXT("AreaCenter"));
	const FName RadiusParameterName(TEXT("AreaRadius"));
	const FName StrengthParameterName(TEXT("Strength"));
	const FName LineColorParameterName(TEXT("LineColor"));

	// Points captured by script only (the Berlin relay flag on its roof) have a token radius: no line for those.
	constexpr float MinShownRadiusCm = 300.f;
	// Room around the circle for the dark halo outside the line.
	constexpr float BorderMarginCm = 150.f;
	// Reaches ground that rises or falls within the radius without painting high roofs and the crane's jib.
	constexpr float ProjectionDepthPerRadius = 0.6f;
	constexpr float StrengthToCapture = 1.f;
	constexpr float StrengthWhileHeld = 0.4f;
	// Over tank trails, scorch marks and impact decals; under the build radius zone (100).
	constexpr int32 AreaDecalSortOrder = 90;
}

USupplyCaptureAreaComponent::USupplyCaptureAreaComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	// Always straight down at world scale, however the supply point is turned or scaled.
	SetUsingAbsoluteRotation(true);
	SetUsingAbsoluteScale(true);
	// Decals project along their local X axis.
	SetRelativeRotation(FRotator(-90.f, 0.f, 0.f));
	SortOrder = SupplyCaptureAreaPrivate::AreaDecalSortOrder;
	FadeScreenSize = 0.f;
	SetVisibleFlag(false);
}

void USupplyCaptureAreaComponent::ShowCaptureArea(const float CaptureRadius, const bool bIsHeldByPlayer,
                                                  const FLinearColor& HolderColor)
{
	using namespace SupplyCaptureAreaPrivate;
	if (CaptureRadius < MinShownRadiusCm or not EnsureAreaMaterial())
	{
		SetVisibility(false);
		return;
	}
	M_AreaMaterial->SetVectorParameterValue(CenterParameterName, FLinearColor(GetComponentLocation()));
	M_AreaMaterial->SetScalarParameterValue(RadiusParameterName, CaptureRadius);
	M_AreaMaterial->SetScalarParameterValue(StrengthParameterName,
	                                        bIsHeldByPlayer ? StrengthWhileHeld : StrengthToCapture);
	// The dark halo keeps its colour: it only separates the line from bright ground.
	const bool bHasTeamColor = HolderColor.A > 0.f;
	M_AreaMaterial->SetVectorParameterValue(LineColorParameterName, bHasTeamColor ? HolderColor : M_DefaultLineColor);
	const float HalfWidth = CaptureRadius + BorderMarginCm;
	DecalSize = FVector(CaptureRadius * ProjectionDepthPerRadius, HalfWidth, HalfWidth);
	SetVisibility(true);
	MarkRenderStateDirty();
}

float USupplyCaptureAreaComponent::GetShownRadius() const
{
	return GetIsAreaShown()
		       ? M_AreaMaterial->K2_GetScalarParameterValue(SupplyCaptureAreaPrivate::RadiusParameterName)
		       : 0.f;
}

float USupplyCaptureAreaComponent::GetShownStrength() const
{
	return GetIsAreaShown()
		       ? M_AreaMaterial->K2_GetScalarParameterValue(SupplyCaptureAreaPrivate::StrengthParameterName)
		       : 0.f;
}

FLinearColor USupplyCaptureAreaComponent::GetShownLineColor() const
{
	return GetIsAreaShown()
		       ? M_AreaMaterial->K2_GetVectorParameterValue(SupplyCaptureAreaPrivate::LineColorParameterName)
		       : FLinearColor::Transparent;
}

bool USupplyCaptureAreaComponent::EnsureAreaMaterial()
{
	if (IsValid(M_AreaMaterial))
	{
		return true;
	}
	if (bM_MaterialLoadFailed)
	{
		return false;
	}
	UMaterialInterface* AreaMaterial = LoadObject<UMaterialInterface>(
		nullptr, SupplyCaptureAreaPrivate::AreaMaterialPath);
	if (not IsValid(AreaMaterial))
	{
		bM_MaterialLoadFailed = true;
		RTSFunctionLibrary::ReportError(FString("Failed to load the supply point capture area material: ")
			+ SupplyCaptureAreaPrivate::AreaMaterialPath);
		return false;
	}
	M_AreaMaterial = UMaterialInstanceDynamic::Create(AreaMaterial, this);
	M_DefaultLineColor = M_AreaMaterial->K2_GetVectorParameterValue(SupplyCaptureAreaPrivate::LineColorParameterName);
	SetDecalMaterial(M_AreaMaterial);
	return true;
}
