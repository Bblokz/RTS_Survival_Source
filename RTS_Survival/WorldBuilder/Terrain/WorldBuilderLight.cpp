// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderLight.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "EngineUtils.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"

namespace WorldBuilderLightPrivate
{
	/** @return The brightest directional light: levels can have a weak fill light next to the sun. */
	UDirectionalLightComponent* FindSun(const UWorld& World)
	{
		UDirectionalLightComponent* Sun = nullptr;
		for (TActorIterator<ADirectionalLight> It(&World); It; ++It)
		{
			UDirectionalLightComponent* const Light = Cast<UDirectionalLightComponent>(It->GetLightComponent());
			if (IsValid(Light) && (not Sun || Light->Intensity > Sun->Intensity))
			{
				Sun = Light;
			}
		}
		return Sun;
	}

	UExponentialHeightFogComponent* FindFog(const UWorld& World)
	{
		const TActorIterator<AExponentialHeightFog> It(&World);
		return It ? It->GetComponent() : nullptr;
	}
}

FWorldBuilderDefaultLight WorldBuilderLight::ReadDefaults(const UWorld& World)
{
	FWorldBuilderDefaultLight Defaults;
	Defaults.Sun = WorldBuilderLightPrivate::FindSun(World);
	Defaults.Fog = WorldBuilderLightPrivate::FindFog(World);
	if (Defaults.Sun.IsValid())
	{
		Defaults.SunRotation = Defaults.Sun->GetComponentRotation();
		Defaults.SunIntensity = Defaults.Sun->Intensity;
		Defaults.Clouds = WorldBuilderCloudShadows::ReadDefaults(*Defaults.Sun);
	}
	if (Defaults.Fog.IsValid())
	{
		Defaults.FogDensity = Defaults.Fog->FogDensity;
	}
	return Defaults;
}

void WorldBuilderLight::Apply(const FWorldBuilderDefaultLight& Defaults, const FWorldBuilderLighting& Lighting)
{
	if (Defaults.Sun.IsValid())
	{
		const FRotator Custom(-Lighting.SunHeight, Lighting.SunYaw, 0.0);
		Defaults.Sun->SetMobility(EComponentMobility::Movable);
		Defaults.Sun->SetWorldRotation(Lighting.bIsCustom ? Custom : Defaults.SunRotation);
		Defaults.Sun->SetIntensity(Defaults.SunIntensity * (Lighting.bIsCustom ? Lighting.SunBrightness : 1.f));
	}
	if (Defaults.Fog.IsValid())
	{
		Defaults.Fog->SetFogDensity(Defaults.FogDensity * (Lighting.bIsCustom ? Lighting.FogDensity : 1.f));
	}
}

void WorldBuilderLight::ApplyFunction(const FWorldBuilderDefaultLight& Defaults, const FWorldBuilderLightFunction& Function)
{
	if (Defaults.Sun.IsValid())
	{
		WorldBuilderCloudShadows::Apply(*Defaults.Sun, Defaults.Clouds, Function);
	}
}

FWorldBuilderLighting WorldBuilderLight::GetShown(const FWorldBuilderDefaultLight& Defaults, const FWorldBuilderLighting& Lighting)
{
	if (Lighting.bIsCustom || not Defaults.Sun.IsValid())
	{
		return Lighting;
	}
	FWorldBuilderLighting Shown = Lighting;
	Shown.SunYaw = static_cast<float>(FRotator::ClampAxis(Defaults.SunRotation.Yaw));
	Shown.SunHeight = static_cast<float>(-FRotator::NormalizeAxis(Defaults.SunRotation.Pitch));
	Shown.SunBrightness = 1.f;
	Shown.FogDensity = 1.f;
	return Shown;
}
