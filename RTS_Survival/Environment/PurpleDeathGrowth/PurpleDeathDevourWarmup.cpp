// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PurpleDeathDevourWarmup.h"

#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Materials/Material.h"
#include "Misc/App.h"

DEFINE_LOG_CATEGORY_STATIC(LogPurpleDeathWarmup, Log, All);

namespace PurpleDeathDevourWarmup
{
	// A short grey moment is better than no coat at all.
	constexpr double MaxWaitSeconds = 6.0;
	constexpr double MsPerSecond = 1000.0;
}

const UObject* FPurpleDeathCoatWarmup::GetMeshAsset(const UMeshComponent& Mesh)
{
	if (const UStaticMeshComponent* const Static = Cast<UStaticMeshComponent>(&Mesh))
	{
		return Static->GetStaticMesh();
	}
	const USkeletalMeshComponent* const Skeletal = Cast<USkeletalMeshComponent>(&Mesh);
	return Skeletal != nullptr ? Skeletal->GetSkeletalMeshAsset() : nullptr;
}

UMeshComponent* FPurpleDeathCoatWarmup::MakeTwin(const UMeshComponent& Mesh, UMaterialInterface& Coat)
{
	// Never registered: it is in no world and draws nothing, it only knows what the real one needs.
	UMeshComponent* const Twin = NewObject<UMeshComponent>(GetTransientPackage(), Mesh.GetClass(), NAME_None, RF_Transient);
	Twin->SetMobility(Mesh.Mobility);
	Twin->SetCastShadow(Mesh.CastShadow);
	Twin->OverrideMaterials = Mesh.OverrideMaterials;
	if (UStaticMeshComponent* const Static = Cast<UStaticMeshComponent>(Twin))
	{
		Static->SetStaticMesh(CastChecked<UStaticMeshComponent>(&Mesh)->GetStaticMesh());
	}
	else if (USkeletalMeshComponent* const Skeletal = Cast<USkeletalMeshComponent>(Twin))
	{
		Skeletal->SetSkeletalMeshAsset(CastChecked<USkeletalMeshComponent>(&Mesh)->GetSkeletalMeshAsset());
	}
	Twin->SetOverlayMaterial(&Coat);
	return Twin;
}

bool FPurpleDeathCoatWarmup::GetIsReady(const UMeshComponent& Mesh, UMaterialInterface& Coat)
{
	const UObject* const Asset = GetMeshAsset(Mesh);
	if (not FApp::CanEverRender() || not IsValid(Asset))
	{
		return true;
	}
	const FKey Key(FObjectKey(Asset), FObjectKey(Mesh.GetClass()), FObjectKey(Coat.GetMaterial()));
	return GetIsReady(Key, [&Mesh, &Coat]() { return MakeTwin(Mesh, Coat); }, GetNameSafe(Coat.GetMaterial()));
}

bool FPurpleDeathCoatWarmup::GetIsReady(UStaticMesh& Mesh, const TSubclassOf<UStaticMeshComponent> Kind,
                                        const TConstArrayView<UMaterialInterface*> Materials)
{
	if (not FApp::CanEverRender() || not IsValid(Kind))
	{
		return true;
	}
	const auto Make = [&Mesh, &Kind, &Materials]() -> UMeshComponent*
	{
		UStaticMeshComponent* const Twin = NewObject<UStaticMeshComponent>(GetTransientPackage(), Kind, NAME_None, RF_Transient);
		Twin->SetMobility(EComponentMobility::Movable);
		for (UMaterialInterface* const Material : Materials)
		{
			Twin->OverrideMaterials.Add(Material);
		}
		// Last: this is what asks the renderer.
		(void)Twin->SetStaticMesh(&Mesh);
		return Twin;
	};
	return GetIsReady(FKey(FObjectKey(&Mesh), FObjectKey(Kind.Get()), FObjectKey()), Make, TEXT("own"));
}

bool FPurpleDeathCoatWarmup::GetIsReady(const FKey& Key, const TFunctionRef<UMeshComponent*()> Make, const FString& Name)
{
	using namespace PurpleDeathDevourWarmup;
	FTwin& Twin = M_Twins.FindOrAdd(Key);
	if (Twin.bIsReady)
	{
		return true;
	}
	const double Now = FPlatformTime::Seconds();
	if (not Twin.Component.IsValid())
	{
		Twin.Component.Reset(Make());
		Twin.StartSeconds = Now;
	}
	const bool bIsCompiling = Twin.Component->IsPSOPrecaching();
	const double Waited = Now - Twin.StartSeconds;
	if (bIsCompiling && Waited < MaxWaitSeconds)
	{
		return false;
	}
	UE_LOG(LogPurpleDeathWarmup, Log, TEXT("RTS_PD_WARMUP mesh=%s coat=%s ms=%.0f in_time=%d"), *GetNameSafe(GetMeshAsset(*Twin.Component)),
	       *Name, Waited * MsPerSecond, bIsCompiling ? 0 : 1);
	Twin.bIsReady = true;
	Twin.Component.Reset();
	return true;
}
