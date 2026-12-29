// Copyright (C) Bas Blokzijl - All rights reserved.

#include "VelbertDecoyTypes.h"
#include "RTS_Survival/Missions/Velbert/VelbertEngine.h"

#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/Actor.h"
#include "Engine/StaticMesh.h"

UStaticMeshComponent* FVelbertDecoyProps::CreateMesh(AActor& Owner, USceneComponent* Root, const FName& Name)
{
	UStaticMeshComponent* const Mesh = Owner.CreateDefaultSubobject<UStaticMeshComponent>(Name);
	Mesh->SetupAttachment(Root);
	Mesh->SetCanEverAffectNavigation(false);
	Mesh->SetReceivesDecals(false);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->ShadowCacheInvalidationBehavior = EShadowCacheInvalidationBehavior::Rigid;
	return Mesh;
}

UPointLightComponent* FVelbertDecoyProps::CreateLamp(AActor& Owner, USceneComponent* Root, const FName& Name)
{
	UPointLightComponent* const Light = Owner.CreateDefaultSubobject<UPointLightComponent>(Name);
	Light->SetupAttachment(Root);
	Light->SetMobility(EComponentMobility::Movable);
	Light->SetIntensityUnits(ELightUnits::Candelas);
	Light->SetCastShadows(false);
	Light->SetIntensity(0.f);
	Light->SetVisibility(false);
	return Light;
}

void FVelbertDecoyProps::ApplyLamps(const TArray<FVelbertDecoyLamp>& Lamps, const TArray<TObjectPtr<UPointLightComponent>>& Lights)
{
	for (int32 Index = 0; Index < Lights.Num(); ++Index)
	{
		if (not Lamps.IsValidIndex(Index) || not IsValid(Lights[Index]))
		{
			continue;
		}
		Lights[Index]->SetRelativeLocation(Lamps[Index].Place);
		Lights[Index]->SetAttenuationRadius(Lamps[Index].Reach);
		Lights[Index]->SetLightColor(Lamps[Index].Color);
	}
}

void FVelbertDecoyProps::DimLamps(const TArray<FVelbertDecoyLamp>& Lamps, const TArray<TObjectPtr<UPointLightComponent>>& Lights,
                                  const float Glow)
{
	for (int32 Index = 0; Index < Lights.Num(); ++Index)
	{
		if (not IsValid(Lights[Index]))
		{
			continue;
		}
		const float Intensity = Lamps.IsValidIndex(Index) ? Lamps[Index].Intensity * Glow : 0.f;
		Lights[Index]->SetVisibility(Intensity > 0.f);
		Lights[Index]->SetIntensity(Intensity);
	}
}

float FVelbertDecoyProps::GetPhase(const AActor& Owner)
{
	constexpr float Scale = 0.000137f;
	constexpr float EastShare = 1.7f;
	const FVector Place = Owner.GetActorLocation();
	return FMath::Frac(FMath::Abs(static_cast<float>(Place.X) + static_cast<float>(Place.Y) * EastShare) * Scale);
}

void FVelbertDecoyProps::WriteFixedData(UStaticMeshComponent& Mesh, const float Wear, const float Phase)
{
	const UStaticMesh* const Asset = Mesh.GetStaticMesh();
	constexpr float NoHeight = 1.f;
	const float Height = IsValid(Asset) ? static_cast<float>(Asset->GetBoundingBox().Max.Z) : NoHeight;
	Mesh.SetCustomPrimitiveDataFloat(VelbertDecoySlots::Wear, Wear);
	Mesh.SetCustomPrimitiveDataFloat(VelbertDecoySlots::Phase, Phase);
	Mesh.SetCustomPrimitiveDataFloat(VelbertDecoySlots::Height, FMath::Max(Height, NoHeight));
}

void FVelbertDecoyProps::WriteLook(UStaticMeshComponent& Mesh, const FVelbertDecoyLook& Look)
{
	Mesh.SetCustomPrimitiveDataFloat(VelbertDecoySlots::Burn, Look.Burn);
	Mesh.SetCustomPrimitiveDataFloat(VelbertDecoySlots::Heat, Look.Heat);
	Mesh.SetCustomPrimitiveDataFloat(VelbertDecoySlots::Glow, Look.Glow);
	Mesh.SetCustomPrimitiveDataFloat(VelbertDecoySlots::Raise, Look.Raise);
	Mesh.SetCustomPrimitiveDataFloat(VelbertDecoySlots::Fold, Look.Fold);
}

void FVelbertDecoyProps::SetShadowsFollow(UStaticMeshComponent& Mesh, const bool bFollow)
{
	const EShadowCacheInvalidationBehavior Wanted = bFollow
		                                                ? EShadowCacheInvalidationBehavior::Always
		                                                : EShadowCacheInvalidationBehavior::Rigid;
	if (Mesh.ShadowCacheInvalidationBehavior == Wanted)
	{
		return;
	}
	Mesh.ShadowCacheInvalidationBehavior = Wanted;
	Mesh.MarkRenderStateDirty();
}

float FVelbertDecoyProps::GetFlicker(const float Alpha, const float Phase)
{
	if (Alpha <= 0.f || Alpha >= 1.f)
	{
		return FMath::Clamp(Alpha, 0.f, 1.f);
	}
	constexpr float Drops = 23.f;
	constexpr float DropDepth = 0.75f;
	const float Drop = FMath::Max(0.f, FMath::Sin(Alpha * Drops + Phase * UE_TWO_PI)) * (1.f - Alpha);
	return FMath::Clamp(FMath::Sqrt(Alpha) - Drop * DropDepth, 0.f, 1.f);
}
