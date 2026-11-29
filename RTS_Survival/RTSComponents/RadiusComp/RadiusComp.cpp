// Copyright (C) 2020-2025 Bas Blokzijl - All rights reserved.


#include "RadiusComp.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

const FName URadiusComp::WeaponArcMaterialParameterName = TEXT("WeaponArc");

URadiusComp::URadiusComp(): M_ZScale(0), M_RenderHeight(0), bM_IsEnabled(true)
{
	PrimaryComponentTick.bCanEverTick = false;
	M_RadiusMesh = nullptr;
	M_Radius = 0.0f;
	M_UnitsPerScale = 1.0f;
	RadiusMeshComponent = nullptr;
}

void URadiusComp::BeginPlay()
{
	Super::BeginPlay();
	// Ensure the owner has a valid root component
	if (not GetOwner()->GetRootComponent())
	{
		RTSFunctionLibrary::ReportError("Owner has no RootComponent in URadiusComp::BeginPlay");
	}
}

void URadiusComp::SetNewMaterial(UMaterialInterface* NewMaterial) 
{
	if (not IsValid(NewMaterial))
	{
		RTSFunctionLibrary::ReportNullErrorComponent(this, "NewMaterial", "RadiusComp::SetNewMaterial");
		return;
	}
	if (IsValid(RadiusMeshComponent))
	{
		RadiusMeshComponent->SetMaterial(0, NewMaterial);
	}
	else
	{
		M_Material = NewMaterial;
	}
}

void URadiusComp::InitRadiusComp(UStaticMesh* RadiusMesh, const float Radius, const float UnitsPerScale,
                                 const float ZScale, const float RenderHeight)
{
	if (not IsValid(RadiusMesh) || Radius <= 0.0f || UnitsPerScale <= 0.0f)
	{
		const FString OwnerName = GetOwner() ? GetOwner()->GetName() : TEXT("NoOwner");
		RTSFunctionLibrary::ReportError(
			"Invalid parameters provided to URadiusComp::InitRadiusComp\nOwner: " + OwnerName);
		return;
	}

	M_RadiusMesh = RadiusMesh;
	M_Radius = Radius;
	M_UnitsPerScale = UnitsPerScale;
	M_ZScale = ZScale > 0 ? ZScale : 1.0f;
	M_RenderHeight = RenderHeight > 0 ? RenderHeight : 0.0f;

	if (IsValid(RadiusMeshComponent))
	{
		RadiusMeshComponent->SetStaticMesh(M_RadiusMesh);
		RadiusMeshComponent->SetRelativeLocation(FVector(0.0f, 0.0f, M_RenderHeight));
		ShowRadius();
	}
}

void URadiusComp::UpdateRadius(float Radius)
{
	if (Radius > 0.0f)
	{
		M_Radius = Radius;
		if (IsValid(RadiusMeshComponent))
		{
			ShowRadius();
		}
	}
	else
	{
		RTSFunctionLibrary::ReportError("Invalid radius provided to URadiusComp::UpdateRadius");
	}
}

void URadiusComp::UpdateArc(const float ArcAngle)
{
	if (ArcAngle >= 0.f)
	{
		M_ArcAngle = ArcAngle;
	}
	else
	{
		// Interpret negative angle as a reset.
		M_ArcAngle = 0.f;
	}

	if (not IsValid(RadiusMeshComponent))
	{
		return;
	}

	UMaterialInstanceDynamic* DynamicMaterial = RadiusMeshComponent->CreateAndSetMaterialInstanceDynamic(0);
	if (not IsValid(DynamicMaterial))
	{
		RTSFunctionLibrary::ReportError("Failed to create dynamic material in URadiusComp::UpdateArc");
		return;
	}

	DynamicMaterial->SetScalarParameterValue(WeaponArcMaterialParameterName, M_ArcAngle);
}

void URadiusComp::SetMaterialScalarParameter(const FName ParameterName, const float RadiusCm)
{
	if (ParameterName.IsNone())
	{
		RTSFunctionLibrary::ReportError("Invalid material parameter name in URadiusComp::SetMaterialScalarParameter");
		return;
	}

	if (not IsValid(RadiusMeshComponent))
	{
		RTSFunctionLibrary::ReportError("Radius mesh component is invalid in URadiusComp::SetMaterialScalarParameter");
		return;
	}

	UMaterialInstanceDynamic* DynamicMaterial = RadiusMeshComponent->CreateAndSetMaterialInstanceDynamic(0);
	if (not IsValid(DynamicMaterial))
	{
		RTSFunctionLibrary::ReportError("Failed to create dynamic material in URadiusComp::SetMaterialScalarParameter");
		return;
	}

	DynamicMaterial->SetScalarParameterValue(ParameterName, RadiusCm);
}

void URadiusComp::CreateRadiusMeshComponent()
{
	if (IsValid(RadiusMeshComponent))
	{
		return;
	}

	RadiusMeshComponent = NewObject<UStaticMeshComponent>(this);
	if (not RadiusMeshComponent)
	{
		RTSFunctionLibrary::ReportError(
			"Failed to create Radius Mesh Component in URadiusComp::ShowRadius");
		return;
	}

	if (M_Material)
	{
		RadiusMeshComponent->SetMaterial(0, M_Material);
		M_Material = nullptr;
	}

	// Set up the mesh component
	RadiusMeshComponent->SetSimulatePhysics(false);
	RadiusMeshComponent->SetStaticMesh(M_RadiusMesh);
	RadiusMeshComponent->AttachToComponent(
		GetOwner()->GetRootComponent(), FAttachmentTransformRules::KeepRelativeTransform);
	UpdateMeshComponentTransform();

	// Set collision settings
	RadiusMeshComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	RadiusMeshComponent->SetCollisionProfileName(TEXT("NoCollision"));
	RadiusMeshComponent->SetCanEverAffectNavigation(false);

	RadiusMeshComponent->SetCastShadow(false);

	RadiusMeshComponent->RegisterComponent();
}

void URadiusComp::UpdateMeshComponentTransform()
{
	if (not IsValid(RadiusMeshComponent))
	{
		return;
	}

	const float ScaleValue = 2.0f * M_Radius / M_UnitsPerScale;
	const FVector NewScale(ScaleValue, ScaleValue, M_ZScale);
	RadiusMeshComponent->SetRelativeScale3D(NewScale);
	RadiusMeshComponent->SetRelativeLocation(FVector(0.0f, 0.0f, M_RenderHeight));
	UpdateArc(M_ArcAngle);
}


void URadiusComp::SetEnabled(const bool bIsEnabled)
{
	bM_IsEnabled = bIsEnabled;
}

void URadiusComp::ShowRadius()
{
	if (not bM_DrawsRadiusMesh)
	{
		HideRadius();
		return;
	}
	if (M_RadiusMesh && M_Radius > 0.0f && M_UnitsPerScale > 0.0f)
	{
		// Check if the mesh component already exists
		if (not IsValid(RadiusMeshComponent))
		{
			CreateRadiusMeshComponent();
		}
		if (not IsValid(RadiusMeshComponent))
		{
			return;
		}

		RadiusMeshComponent->SetHiddenInGame(false);
		// If component exists, make sure it's visible and update scale in case parameters changed
		RadiusMeshComponent->SetVisibility(true);
		UpdateMeshComponentTransform();
		RTSFunctionLibrary::PrintString("My render height: " + FString::SanitizeFloat(RadiusMeshComponent->GetRelativeLocation().Z)
			+ "\n Set value: " + FString::SanitizeFloat(M_RenderHeight));
	}
	else
	{
		const FString OwnerName = GetOwner() ? GetOwner()->GetName() : TEXT("NoOwner");
		RTSFunctionLibrary::ReportError(
			"Invalid parameters in URadiusComp::ShowRadius\nOwner: " + OwnerName);
	}
}

void URadiusComp::HideRadius()
{
	if (IsValid(RadiusMeshComponent))
	{
		RadiusMeshComponent->SetHiddenInGame(true);
	}
}
