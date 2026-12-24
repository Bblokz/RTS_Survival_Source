// Copyright (C) Bas Blokzijl - All rights reserved.

#include "HarvestRotorComponent.h"
#include "Components/MeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/DamageType.h"

#include "Components/SceneComponent.h"
#include "RTS_Survival/RTSComponents/ArmorCalculationComponent/ArmorCalculation.h"
#include "RTS_Survival/RTSComponents/ArmorComponent/Armor.h"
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
	if (not bM_RearThinned && M_TurretRearArmorMlt < 1.f)
	{
		ThinTurretRear();
	}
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

void UHarvestRotorComponent::ThinTurretRear()
{
	// The vehicle's graph registers the turret plates, some time after spawning.
	const AActor* const Turret = GetOwner();
	const AActor* const Hull = IsValid(Turret) ? Turret->GetParentActor() : nullptr;
	const AActor* const Holders[] = {Hull, Turret};
	for (const AActor* const Holder : Holders)
	{
		UArmorCalculation* const Armour =
			IsValid(Holder) ? Holder->FindComponentByClass<UArmorCalculation>() : nullptr;
		if (not IsValid(Armour))
		{
			continue;
		}
		const FArmorSetup Setup = Armour->GetArmorSetup();
		UMeshComponent* const Meshes[] = {Setup.MeshWithArmor0, Setup.MeshWithArmor1, Setup.MeshWithArmor2};
		for (UMeshComponent* const Mesh : Meshes)
		{
			// Only registered meshes: the armour component reports an error for any other.
			if (not IsValid(Mesh) || Mesh->GetOwner() != Turret)
			{
				continue;
			}
			bM_RearThinned |=
				Armour->MultiplyArmorOfPlateType(Mesh, EArmorPlate::Turret_Rear, M_TurretRearArmorMlt)
				|| Armour->MultiplyArmorOfPlateType(Mesh, EArmorPlate::Turret_SidesAndRear, M_TurretRearArmorMlt);
		}
	}
}
