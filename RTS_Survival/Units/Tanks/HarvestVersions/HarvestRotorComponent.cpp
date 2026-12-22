// Copyright (C) Bas Blokzijl - All rights reserved.

#include "HarvestRotorComponent.h"
#include "Components/MeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/DamageType.h"

#include "Components/SceneComponent.h"
#include "RTS_Survival/Weapons/Turret/CPPTurretsMaster.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"

namespace
{
	constexpr float SecondsPerStep = 0.35f;
}

UHarvestRotorComponent::UHarvestRotorComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
}

void UHarvestRotorComponent::BeginPlay()
{
	Super::BeginPlay();
	TInlineComponentArray<USceneComponent*> Components(GetOwner());
	for (USceneComponent* const Component : Components)
	{
		if (Component->GetName() == M_MeshName.ToString())
		{
			M_Mesh = Component;
			Component->SetMobility(EComponentMobility::Movable);
		}
	}
	if (not M_Mesh.IsValid())
	{
		SetComponentTickEnabled(false);
	}
}

void UHarvestRotorComponent::TickComponent(const float DeltaTime, const ELevelTick TickType,
                                           FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (not M_Mesh.IsValid())
	{
		return;
	}
	if (not bM_OneStepPerShot)
	{
		M_Mesh->AddLocalRotation(M_Turn * DeltaTime);
		return;
	}
	const int32 Rounds = GetRoundsLeft();
	if (M_LastRounds != INDEX_NONE && Rounds < M_LastRounds)
	{
		M_StepLeft += static_cast<float>(M_LastRounds - Rounds);
	}
	M_LastRounds = Rounds;
	if (M_StepLeft <= 0.f)
	{
		return;
	}
	const float Share = FMath::Min(M_StepLeft, DeltaTime / SecondsPerStep);
	M_StepLeft -= Share;
	M_Mesh->AddLocalRotation(M_Turn * Share);
}

int32 UHarvestRotorComponent::GetRoundsLeft() const
{
	ACPPTurretsMaster* const Turret = Cast<ACPPTurretsMaster>(GetOwner());
	if (not IsValid(Turret))
	{
		return INDEX_NONE;
	}
	const UWeaponState* const MainGun = Turret->GetMainGun();
	return IsValid(MainGun) ? MainGun->GetCurrentMagCapacity() : INDEX_NONE;
}
