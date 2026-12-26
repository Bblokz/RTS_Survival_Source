// Copyright (C) Bas Blokzijl - All rights reserved.

#include "SearchlightShutterComponent.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/LightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Weapons/Turret/CPPTurretsMaster.h"
#include "TimerManager.h"

namespace SearchlightShutterConstants
{
	const FName SlatsTag(TEXT("SearchlightSlats"));
	const FName LampTag(TEXT("SearchlightLamp"));
	// Looking for a target a few times a second is enough; the slats move every frame.
	constexpr float IdleTickInterval = 0.2f;
	// The slat mesh is modelled this wide.
	constexpr float SlatMeshWidthCm = 100.f;
	constexpr float BeamVisibleAlpha = 0.5f;
}

USearchlightShutterComponent::USearchlightShutterComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
}

void USearchlightShutterComponent::BeginPlay()
{
	Super::BeginPlay();
	if (UWorld* const World = GetWorld())
	{
		// The vehicle sets its lamps up in its own BeginPlay, which comes after that of its turret.
		World->GetTimerManager().SetTimerForNextTick(this, &USearchlightShutterComponent::InitShutters);
	}
}

void USearchlightShutterComponent::InitShutters()
{
	const AActor* const Owner = GetOwner();
	if (not IsValid(Owner))
	{
		return;
	}
	M_Turret = Cast<ACPPTurretsMaster>(GetOwner());
	M_SlatMeshes = Owner->FindComponentByTag<UInstancedStaticMeshComponent>(SearchlightShutterConstants::SlatsTag);
	if (not GetIsValidTurret() || not GetIsValidSlatMeshes())
	{
		return;
	}
	InitShutters_AddSlats();
	InitShutters_FindLamps();
	InitShutters_FindLens();
	ApplyOpenAlpha();
	SetComponentTickInterval(SearchlightShutterConstants::IdleTickInterval);
	SetComponentTickEnabled(true);
}

void USearchlightShutterComponent::InitShutters_AddSlats()
{
	M_SlatMeshes->ClearInstances();
	for (const FSearchlightSlat& Slat : M_Slats)
	{
		M_SlatMeshes->AddInstance(GetSlatTransform(Slat));
	}
}

void USearchlightShutterComponent::InitShutters_FindLamps()
{
	if (not M_Lamps.IsEmpty())
	{
		// Reading the brightness again would read a dimmed lamp.
		return;
	}
	AddLampsOf(*GetOwner());
	if (const AActor* const Vehicle = GetOwner()->GetAttachParentActor())
	{
		AddLampsOf(*Vehicle);
	}
}

void USearchlightShutterComponent::AddLampsOf(const AActor& LampOwner)
{
	using namespace SearchlightShutterConstants;
	const TInlineComponentArray<ULightComponent*> Lights(&LampOwner);
	for (ULightComponent* const Light : Lights)
	{
		if (IsValid(Light) && Light->ComponentHasTag(LampTag))
		{
			FSearchlightLamp& Lamp = M_Lamps.AddDefaulted_GetRef();
			Lamp.Light = Light;
			Lamp.OpenIntensity = Light->Intensity;
		}
	}
	const TInlineComponentArray<UStaticMeshComponent*> Meshes(&LampOwner);
	for (UStaticMeshComponent* const Mesh : Meshes)
	{
		if (IsValid(Mesh) && Mesh->ComponentHasTag(LampTag))
		{
			M_Beams.AddUnique(Mesh);
		}
	}
}

void USearchlightShutterComponent::InitShutters_FindLens()
{
	USkeletalMeshComponent* const TurretMesh = GetOwner()->FindComponentByClass<USkeletalMeshComponent>();
	const bool bHasLensSlot = IsValid(TurretMesh) && M_LensMaterialSlot >= 0
		&& M_LensMaterialSlot < TurretMesh->GetNumMaterials();
	if (bHasLensSlot && not IsValid(M_LensMaterial))
	{
		M_LensMaterial = TurretMesh->CreateDynamicMaterialInstance(M_LensMaterialSlot);
	}
}

void USearchlightShutterComponent::TickComponent(const float DeltaTime, const ELevelTick TickType,
                                                 FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	// No validators: at the end of the vehicle these go before this component, which is not an error.
	if (not M_Turret.IsValid() || not M_SlatMeshes.IsValid())
	{
		SetComponentTickEnabled(false);
		return;
	}
	if (M_Motion.Advance(M_Turret->GetHasTargetOrGroundOrder(), DeltaTime, M_MoveSeconds, M_StayOpenSeconds))
	{
		ApplyOpenAlpha();
	}
	SetComponentTickInterval(M_Motion.GetIsAtRest() ? SearchlightShutterConstants::IdleTickInterval : 0.f);
}

FTransform USearchlightShutterComponent::GetSlatTransform(const FSearchlightSlat& Slat) const
{
	const float EasedAlpha = FMath::SmoothStep(0.f, 1.f, M_Motion.GetOpenAlpha());
	const FRotator Rotation(FMath::Lerp(M_ClosedPitch, M_OpenPitch, EasedAlpha), 0.f, 0.f);
	const FVector Scale(1.f, Slat.WidthCm / SearchlightShutterConstants::SlatMeshWidthCm, 1.f);
	return FTransform(Rotation, Slat.Hinge, Scale);
}

void USearchlightShutterComponent::ApplyOpenAlpha() const
{
	ApplySlats();
	ApplyLamps();
	if (IsValid(M_LensMaterial))
	{
		M_LensMaterial->SetScalarParameterValue(M_LensStrengthParameter, M_LensStrength * M_Motion.GetOpenAlpha());
	}
}

void USearchlightShutterComponent::ApplySlats() const
{
	for (int32 SlatIndex = 0; SlatIndex < M_Slats.Num(); ++SlatIndex)
	{
		constexpr bool bWorldSpace = false;
		constexpr bool bTeleport = true;
		const bool bIsLast = SlatIndex == M_Slats.Num() - 1;
		M_SlatMeshes->UpdateInstanceTransform(SlatIndex, GetSlatTransform(M_Slats[SlatIndex]), bWorldSpace, bIsLast,
		                                      bTeleport);
	}
}

void USearchlightShutterComponent::ApplyLamps() const
{
	const float OpenAlpha = M_Motion.GetOpenAlpha();
	for (const FSearchlightLamp& Lamp : M_Lamps)
	{
		if (ULightComponent* const Light = Lamp.Light.Get())
		{
			Light->SetIntensity(Lamp.OpenIntensity * OpenAlpha);
			Light->SetVisibility(OpenAlpha > 0.f);
		}
	}
	for (const TWeakObjectPtr<UStaticMeshComponent>& WeakBeam : M_Beams)
	{
		if (UStaticMeshComponent* const Beam = WeakBeam.Get())
		{
			Beam->SetVisibility(OpenAlpha > SearchlightShutterConstants::BeamVisibleAlpha);
		}
	}
}

bool USearchlightShutterComponent::GetIsValidTurret() const
{
	if (M_Turret.IsValid())
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
		this, "M_Turret (the owner must be a turret)", "USearchlightShutterComponent::GetIsValidTurret", GetOwner());
	return false;
}

bool USearchlightShutterComponent::GetIsValidSlatMeshes() const
{
	if (M_SlatMeshes.IsValid())
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
		this, "M_SlatMeshes (instanced static mesh tagged SearchlightSlats)",
		"USearchlightShutterComponent::GetIsValidSlatMeshes", GetOwner());
	return false;
}
