// Copyright (C) 2020-2026 Bas Blokzijl - All rights reserved.

#include "BxpVatLoopMeshes.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInterface.h"

DEFINE_LOG_CATEGORY_STATIC(LogBxpVatLoop, Log, All);

void FBxpVatLoopMeshes::Init(const AActor& Owner)
{
	M_Meshes.Reset();
	M_LoopSeconds.Reset();
	TInlineComponentArray<UStaticMeshComponent*> MeshComponents(&Owner);
	const FName Tag(BxpVatLoopPrimitiveData::ComponentTag);
	for (UStaticMeshComponent* Mesh : MeshComponents)
	{
		if (not IsValid(Mesh) || not Mesh->ComponentHasTag(Tag))
		{
			continue;
		}
		Mesh->SetVisibility(false);
		M_Meshes.Add(Mesh);
		M_LoopSeconds.Add(GetLoopSeconds(*Mesh));
	}
	M_StartTime = -1.f;
	if (M_Meshes.Num() > 0)
	{
		UE_LOG(LogBxpVatLoop, Log, TEXT("RTS_BXP_VATLOOP init owner=%s meshes=%d"), *Owner.GetName(), M_Meshes.Num());
	}
}

void FBxpVatLoopMeshes::ShowAndRestart(const UWorld* World)
{
	if (M_Meshes.Num() == 0 || not IsValid(World))
	{
		return;
	}
	M_StartTime = World->GetTimeSeconds();
	for (UStaticMeshComponent* Mesh : GetMeshes())
	{
		SetClock(*Mesh, M_StartTime);
		Mesh->SetVisibility(true);
	}
	UE_LOG(LogBxpVatLoop, Log, TEXT("RTS_BXP_VATLOOP show start=%.2f meshes=%d"), M_StartTime, M_Meshes.Num());
}

void FBxpVatLoopMeshes::Hide()
{
	if (M_Meshes.Num() == 0)
	{
		return;
	}
	for (UStaticMeshComponent* Mesh : GetMeshes())
	{
		Mesh->SetVisibility(false);
	}
	M_StartTime = -1.f;
	UE_LOG(LogBxpVatLoop, Log, TEXT("RTS_BXP_VATLOOP hide meshes=%d"), M_Meshes.Num());
}

void FBxpVatLoopMeshes::Freeze(const UWorld* World)
{
	if (M_Meshes.Num() == 0 || M_StartTime < 0.f || not IsValid(World))
	{
		return;
	}
	const float Elapsed = World->GetTimeSeconds() - M_StartTime;
	for (int32 Index = 0; Index < M_Meshes.Num(); ++Index)
	{
		UStaticMeshComponent* Mesh = M_Meshes[Index].Get();
		if (not IsValid(Mesh))
		{
			continue;
		}
		const float LoopSeconds = M_LoopSeconds.IsValidIndex(Index) ? M_LoopSeconds[Index] : 0.f;
		const float Phase = LoopSeconds > KINDA_SMALL_NUMBER ? FMath::Frac(Elapsed / LoopSeconds) : 0.f;
		SetClock(*Mesh, -1.f - Phase);
	}
	M_StartTime = -1.f;
}

TArray<UStaticMeshComponent*> FBxpVatLoopMeshes::GetMeshes() const
{
	TArray<UStaticMeshComponent*> Meshes;
	for (const TWeakObjectPtr<UStaticMeshComponent>& Mesh : M_Meshes)
	{
		if (Mesh.IsValid())
		{
			Meshes.Add(Mesh.Get());
		}
	}
	return Meshes;
}

void FBxpVatLoopMeshes::SetClock(UStaticMeshComponent& Mesh, const float Clock)
{
	Mesh.SetCustomPrimitiveDataFloat(BxpVatLoopPrimitiveData::ClockIndex, Clock);
}

float FBxpVatLoopMeshes::GetLoopSeconds(const UStaticMeshComponent& Mesh)
{
	const UMaterialInterface* Material = Mesh.GetMaterial(0);
	float LoopSeconds = 0.f;
	if (IsValid(Material))
	{
		(void)Material->GetScalarParameterValue(FHashedMaterialParameterInfo(FName(BxpVatLoopPrimitiveData::LoopSecondsParameter)),
		                                        LoopSeconds);
	}
	return LoopSeconds;
}
