// Copyright (C) Bas Blokzijl - All rights reserved.

#include "VelbertGunsProps.h"

#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "RTS_Survival/Environment/Warsaw/Vault/WarsawVaultTypes.h"

namespace VelbertLampConstants
{
	constexpr float IntensityCandelas = 14.f;
	constexpr float ReachCm = 750.f;
	constexpr float FadeStartCm = 7000.f;
	constexpr float FadeRangeCm = 1500.f;
	const FLinearColor Amber = FLinearColor(1.f, 0.56f, 0.22f);
}

UPointLightComponent* FVelbertGunsProps::CreateLamp(AActor& Owner, USceneComponent* Root, const FName& Name)
{
	UPointLightComponent* const Lamp = Owner.CreateDefaultSubobject<UPointLightComponent>(Name);
	Lamp->SetupAttachment(Root);
	Lamp->SetMobility(EComponentMobility::Movable);
	Lamp->IntensityUnits = ELightUnits::Candelas;
	Lamp->SetIntensity(VelbertLampConstants::IntensityCandelas);
	Lamp->SetAttenuationRadius(VelbertLampConstants::ReachCm);
	Lamp->SetLightColor(VelbertLampConstants::Amber);
	Lamp->SetCastShadows(false);
	Lamp->MaxDrawDistance = VelbertLampConstants::FadeStartCm + VelbertLampConstants::FadeRangeCm;
	Lamp->MaxDistanceFadeRange = VelbertLampConstants::FadeRangeCm;
	Lamp->SetVisibility(false);
	return Lamp;
}

void FVelbertGunsProps::SetLampLit(UPointLightComponent* Lamp, const bool bIsLit)
{
	if (not IsValid(Lamp))
	{
		return;
	}
	Lamp->SetVisibility(bIsLit);
}

void FVelbertGunsProps::ShowPart(UStaticMeshComponent* Mesh, const bool bIsShown)
{
	if (not IsValid(Mesh))
	{
		return;
	}
	Mesh->SetVisibility(bIsShown);
	Mesh->SetHiddenInGame(not bIsShown);
	if (bIsShown)
	{
		FWarsawVaultProps::SetupBlockerCollision(Mesh);
		return;
	}
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}
