// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderLampLights.h"

#include "Components/PointLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Engine/World.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderTerrain.h"

namespace WorldBuilderLampLightsPrivate
{
	// The settings of the fires and lamps in Berlin and Domruine (Tools/BerlinMap/atmosphere/atmosphere_place.py): a plain
	// falloff, so that the reach is what the player sees, and nothing that costs more than the light itself.
	constexpr float FullIntensity = 25.f;
	constexpr float FalloffExponent = 2.4f;
	constexpr float SpecularScale = 0.3f;
	constexpr float SourceRadiusCm = 30.f;
	// Inside this share of its cone a spot has its full brightness.
	constexpr float InnerConeShare = 0.6f;
	// Fires need no more steps than this to look alive.
	constexpr float RhythmStepSeconds = 0.05f;
}

AWorldBuilderLampLights::AWorldBuilderLampLights()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	PrimaryActorTick.TickInterval = WorldBuilderLampLightsPrivate::RhythmStepSeconds;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

void AWorldBuilderLampLights::Init(const UWorldBuilderTerrain& Terrain)
{
	M_Terrain = &Terrain;
}

bool AWorldBuilderLampLights::GetIsValidTerrain() const
{
	if (IsValid(M_Terrain))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, TEXT("M_Terrain"), TEXT("GetIsValidTerrain"), this);
	return false;
}

void AWorldBuilderLampLights::Tick(const float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const double Seconds = GetWorld()->GetTimeSeconds();
	for (const TPair<int32, FWorldBuilderLamp>& Shown : M_Shown)
	{
		const FWorldBuilderLampLook& Look = Shown.Value.Look;
		UPointLightComponent* const Light = M_Lights.FindRef(Shown.Key);
		if (Look.Rhythm != EWorldBuilderLampRhythm::Steady && IsValid(Light))
		{
			Light->SetIntensity(Look.Brightness * WorldBuilderLampLightsPrivate::FullIntensity
				* WorldBuilderLamps::GetRhythm(Look.Rhythm, Shown.Key, Seconds));
		}
	}
}

void AWorldBuilderLampLights::Sync(const TArray<FWorldBuilderLamp>& Lamps)
{
	RemoveMissing(Lamps);
	if (Lamps.IsEmpty() || not GetIsValidTerrain())
	{
		SetActorTickEnabled(false);
		return;
	}
	bool bHasRhythm = false;
	for (const FWorldBuilderLamp& Lamp : Lamps)
	{
		bHasRhythm |= Lamp.Look.Rhythm != EWorldBuilderLampRhythm::Steady;
		UPointLightComponent* Light = M_Lights.FindRef(Lamp.Key);
		const FWorldBuilderLamp* const Shown = M_Shown.Find(Lamp.Key);
		if (IsValid(Light) && Shown && *Shown == Lamp)
		{
			continue;
		}
		if (not IsValid(Light))
		{
			Light = CreateLight(Lamp);
			M_Lights.Add(Lamp.Key, Light);
		}
		M_Shown.Add(Lamp.Key, Lamp);
		ApplyLook(*Light, Lamp.Look);
		Place(*Light, Lamp);
	}
	SetActorTickEnabled(bHasRhythm);
}

void AWorldBuilderLampLights::RemoveMissing(const TArray<FWorldBuilderLamp>& Lamps)
{
	TArray<int32> OldKeys;
	M_Lights.GetKeys(OldKeys);
	for (const int32 Key : OldKeys)
	{
		// A light that became a spot, or the other way around, is another kind of component.
		const FWorldBuilderLamp* const Lamp = WorldBuilderLamps::Find(Lamps, Key);
		const FWorldBuilderLamp* const Shown = M_Shown.Find(Key);
		if (Lamp && Shown && Lamp->Look.Shape == Shown->Look.Shape)
		{
			continue;
		}
		if (UPointLightComponent* const Light = M_Lights.FindRef(Key))
		{
			Light->DestroyComponent();
		}
		M_Lights.Remove(Key);
		M_Shown.Remove(Key);
	}
}

UPointLightComponent* AWorldBuilderLampLights::CreateLight(const FWorldBuilderLamp& Lamp)
{
	using namespace WorldBuilderLampLightsPrivate;
	const bool bIsSpot = Lamp.Look.Shape == EWorldBuilderLampShape::Spot;
	UClass* const LightClass = bIsSpot ? USpotLightComponent::StaticClass() : UPointLightComponent::StaticClass();
	UPointLightComponent* const Light = NewObject<UPointLightComponent>(this, LightClass);
	Light->SetupAttachment(GetRootComponent());
	Light->SetMobility(EComponentMobility::Movable);
	Light->IntensityUnits = ELightUnits::Unitless;
	Light->bUseInverseSquaredFalloff = false;
	Light->LightFalloffExponent = FalloffExponent;
	Light->SpecularScale = SpecularScale;
	Light->SourceRadius = SourceRadiusCm;
	Light->CastShadows = false;
	Light->bAffectTranslucentLighting = false;
	Light->IndirectLightingIntensity = 0.f;
	Light->VolumetricScatteringIntensity = 0.f;
	Light->bAffectGlobalIllumination = false;
	Light->SetCanEverAffectNavigation(false);
	Light->RegisterComponent();
	return Light;
}

void AWorldBuilderLampLights::Place(UPointLightComponent& Light, const FWorldBuilderLamp& Lamp) const
{
	const double GroundZ = M_Terrain->GetGroundZ(FVector(Lamp.Position, 0.0));
	Light.SetWorldLocationAndRotation(FVector(Lamp.Position, GroundZ + Lamp.Look.HeightCm),
	                                  FRotator(-Lamp.Look.Tilt, Lamp.Yaw, 0.0));
}

void AWorldBuilderLampLights::ApplyLook(UPointLightComponent& Light, const FWorldBuilderLampLook& Look)
{
	using namespace WorldBuilderLampLightsPrivate;
	Light.SetIntensity(Look.Brightness * FullIntensity);
	Light.SetLightColor(Look.Color);
	Light.SetAttenuationRadius(Look.RadiusCm);
	USpotLightComponent* const Spot = Cast<USpotLightComponent>(&Light);
	if (not IsValid(Spot))
	{
		return;
	}
	// The engine measures from the middle of the cone to its side.
	const float Outer = Look.Cone * 0.5f;
	Spot->SetInnerConeAngle(Outer * InnerConeShare);
	Spot->SetOuterConeAngle(Outer);
}

void AWorldBuilderLampLights::SyncHeights(const FBox2D& WorldRect)
{
	if (M_Lights.IsEmpty() || not GetIsValidTerrain())
	{
		return;
	}
	for (const TPair<int32, FWorldBuilderLamp>& Shown : M_Shown)
	{
		UPointLightComponent* const Light = M_Lights.FindRef(Shown.Key);
		if (IsValid(Light) && WorldRect.IsInsideOrOn(Shown.Value.Position))
		{
			Place(*Light, Shown.Value);
		}
	}
}

int32 AWorldBuilderLampLights::GetShownCount() const
{
	int32 Count = 0;
	for (const TPair<int32, TObjectPtr<UPointLightComponent>>& Light : M_Lights)
	{
		const bool bIsShown = IsValid(Light.Value) && Light.Value->IsRegistered() && Light.Value->IsVisible()
			&& Light.Value->Intensity > 0.f;
		Count += bIsShown ? 1 : 0;
	}
	return Count;
}
