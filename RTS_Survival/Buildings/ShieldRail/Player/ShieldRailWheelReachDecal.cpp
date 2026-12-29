// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailWheelReachDecal.h"

#include "Components/DecalComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "RTS_Survival/Buildings/ShieldRail/HarvestCart/ShieldRailHarvestCartSettings.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace ShieldRailWheelReachDecalPrivate
{
	// Room for the dark edge outside the border.
	constexpr double Margin = 300.0;
	// The ground may lie higher or lower than the track.
	constexpr double Depth = 1500.0;
	// Over tyre marks and scorched ground, and over the build zone.
	constexpr int32 SortOrder = 101;
	const FRotator Down(-90.0, 0.0, 0.0);

	FName MakeName(const TCHAR* Kind, const int32 Index)
	{
		return FName(*FString::Printf(TEXT("%s%d"), Kind, Index));
	}
}

AShieldRailWheelReachDecal::AShieldRailWheelReachDecal()
{
	PrimaryActorTick.bCanEverTick = false;
	M_Decal = CreateDefaultSubobject<UDecalComponent>(TEXT("Reach"));
	SetRootComponent(M_Decal);
	M_Decal->SetRelativeRotation(ShieldRailWheelReachDecalPrivate::Down);
	M_Decal->SortOrder = ShieldRailWheelReachDecalPrivate::SortOrder;
	// It is large at every zoom.
	M_Decal->FadeScreenSize = 0.f;
	M_Decal->SetVisibility(false);
}

bool AShieldRailWheelReachDecal::GetHasMaterial()
{
	if (IsValid(M_Material))
	{
		return true;
	}
	UMaterialInterface* Material = GetDefault<UShieldRailHarvestCartSettings>()->ReachMaterial.LoadSynchronous();
	if (not IsValid(Material))
	{
		RTSFunctionLibrary::ReportError(TEXT("The material of the bucket wheel cart's reach is missing."
			"\n see UShieldRailHarvestCartSettings::ReachMaterial"));
		return false;
	}
	M_Material = UMaterialInstanceDynamic::Create(Material, this);
	M_Decal->SetDecalMaterial(M_Material);
	return IsValid(M_Material);
}

void AShieldRailWheelReachDecal::Show(const FShieldRailWheelReachView& View)
{
	M_View = View;
	const bool bIsShown = not View.Places.IsEmpty() && GetHasMaterial();
	if (bIsShown)
	{
		FitBox();
		SetParameters();
	}
	M_Decal->SetVisibility(bIsShown);
}

void AShieldRailWheelReachDecal::FitBox() const
{
	using namespace ShieldRailWheelReachDecalPrivate;
	FBox Bounds(ForceInit);
	for (const FTransform& Place : M_View.Places)
	{
		Bounds += Place.GetLocation();
	}
	const FVector Extent = Bounds.GetExtent();
	const double Beside = ShieldRailWheelReach::GetFarthest() + Margin;
	// A decal points along its X axis: straight down its Y lies along the Y of the world, and its Z along the X.
	M_Decal->DecalSize = FVector(Extent.Z + Depth, Extent.Y + Beside, Extent.X + Beside);
	M_Decal->SetWorldLocationAndRotation(Bounds.GetCenter(), Down);
	M_Decal->MarkRenderStateDirty();
}

void AShieldRailWheelReachDecal::SetParameters() const
{
	using namespace ShieldRailWheelReachDecalPrivate;
	M_Material->SetScalarParameterValue(TEXT("PlaceCount"), M_View.Places.Num());
	for (int32 Index = 0; Index < M_View.Places.Num(); ++Index)
	{
		const FTransform& Place = M_View.Places[Index];
		const FVector2D Pivot = ShieldRailWheelReach::GetPivot(Place);
		const double Yaw = FMath::DegreesToRadians(Place.Rotator().Yaw);
		M_Material->SetVectorParameterValue(MakeName(TEXT("Place"), Index), FLinearColor(Pivot.X, Pivot.Y, Yaw, 0.f));
	}
	M_Material->SetScalarParameterValue(TEXT("OreCount"), M_View.Ore.Num());
	for (int32 Index = 0; Index < M_View.Ore.Num(); ++Index)
	{
		const FVector& Ore = M_View.Ore[Index];
		M_Material->SetVectorParameterValue(MakeName(TEXT("Ore"), Index), FLinearColor(Ore.X, Ore.Y, 0.f, 0.f));
	}
	M_Material->SetScalarParameterValue(TEXT("NearestCm"), ShieldRailWheelReach::GetNearest());
	M_Material->SetScalarParameterValue(TEXT("FarthestCm"), ShieldRailWheelReach::GetFarthest());
	M_Material->SetScalarParameterValue(TEXT("HalfAngleDegrees"), ShieldRailWheelReach::HalfAngle);
	M_Material->SetScalarParameterValue(TEXT("RightFanDegrees"), ShieldRailWheelReach::GetFanYaw(1.0));
	M_Material->SetScalarParameterValue(TEXT("LeftFanDegrees"), ShieldRailWheelReach::GetFanYaw(-1.0));
}
