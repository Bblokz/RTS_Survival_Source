// Copyright (C) Bas Blokzijl - All rights reserved.

#include "MoltenMetalBehaviour.h"

#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "RTS_Survival/Behaviours/BehaviourComp.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/RTSComponents/ArmorCalculationComponent/ArmorCalculation.h"
#include "RTS_Survival/Subsystems/FireSubsystem/ERTSFireType.h"
#include "RTS_Survival/Subsystems/FireSubsystem/FRTSFireEffectParams.h"
#include "RTS_Survival/Subsystems/FireSubsystem/RTSFireSubsystem.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Weapons/WeaponData/FRTSWeaponHelpers/FRTSWeaponHelpers.h"

namespace MoltenMetalBehaviourConstants
{
	constexpr float DefaultDurationSeconds = 8.f;
	// The component's own 2 s interval would burn in four big jumps.
	constexpr float TickIntervalSeconds = 0.5f;
	constexpr float FireHeightCm = 120.f;
	constexpr float FireScale = 0.8f;
	constexpr float NormalArmorMlt = 1.f;
}

UMoltenMetalBehaviour::UMoltenMetalBehaviour()
{
	bM_UsesTick = true;
	M_ComponentTickIntervalSeconds = MoltenMetalBehaviourConstants::TickIntervalSeconds;
	BehaviourLifeTime = EBehaviourLifeTime::Timed;
	BehaviourStackRule = EBehaviourStackRule::Refresh;
	BehaviourIcon = EBehaviourIcon::MoltenMetal;
	M_BuffType = EBuffDebuffType::Debuff;
	M_LifeTimeDuration = MoltenMetalBehaviourConstants::DefaultDurationSeconds;
	M_TitleText = TEXT("Molten Metal");
	M_DisplayText = TEXT("The vehicle burns and its armor is weaker until the metal cools.");
	M_DamageEvent = FRTSWeaponHelpers::MakeBasicDamageEvent(ERTSDamageType::Fire);
}

void UMoltenMetalBehaviour::ApplyToVehicle(AActor* HitActor, const FMoltenMetalSettings& Settings)
{
	if (not Settings.GetIsEnabled() || not IsValid(Cast<ATankMaster>(HitActor)))
	{
		return;
	}
	UBehaviourComp* const BehaviourComponent = HitActor->FindComponentByClass<UBehaviourComp>();
	if (not IsValid(BehaviourComponent))
	{
		return;
	}
	// Configured before the Refresh stack rule runs: OnRefreshed copies the settings of this new instance.
	BehaviourComponent->AddBehaviourWithDurationConfigured(
		UMoltenMetalBehaviour::StaticClass(),
		Settings.DurationSeconds,
		[Settings](UBehaviour& NewBehaviour)
		{
			if (UMoltenMetalBehaviour* const MoltenMetal = Cast<UMoltenMetalBehaviour>(&NewBehaviour))
			{
				MoltenMetal->M_Settings = Settings;
			}
		});
}

void UMoltenMetalBehaviour::OnAdded(AActor* BehaviourOwner)
{
	Super::OnAdded(BehaviourOwner);
	M_TankMaster = Cast<ATankMaster>(BehaviourOwner);
	StartBurning();
}

void UMoltenMetalBehaviour::OnRemoved(AActor* BehaviourOwner)
{
	StopFireEffect();
	// No validator: the tank may already be gone while it is being destroyed, which is no error here.
	if (M_TankMaster.IsValid())
	{
		SetVehicleArmorMultiplier(MoltenMetalBehaviourConstants::NormalArmorMlt);
	}
	Super::OnRemoved(BehaviourOwner);
	M_TankMaster.Reset();
	M_FireSubsystem.Reset();
}

void UMoltenMetalBehaviour::OnTick(const float DeltaTime)
{
	Super::OnTick(DeltaTime);
	if (not GetIsValidTankMaster() || FRTSNetRole::GetIsConnectedClient(*M_TankMaster) || not M_Settings.GetIsEnabled())
	{
		return;
	}
	const float DamagePerSecond = M_Settings.TotalDamage / M_Settings.DurationSeconds;
	const float DamageAmount = FMath::Min(DamagePerSecond * FMath::Max(DeltaTime, 0.f), M_RemainingDamage);
	if (DamageAmount <= 0.f)
	{
		return;
	}
	M_RemainingDamage -= DamageAmount;
	// Last: this may kill the vehicle and remove this behaviour.
	M_TankMaster->TakeDamage(DamageAmount, M_DamageEvent, nullptr, nullptr);
}

void UMoltenMetalBehaviour::OnRefreshed(UBehaviour* RefreshingBehaviour)
{
	Super::OnRefreshed(RefreshingBehaviour);
	const UMoltenMetalBehaviour* const RefreshingMoltenMetal = Cast<UMoltenMetalBehaviour>(RefreshingBehaviour);
	if (not IsValid(RefreshingMoltenMetal))
	{
		return;
	}
	M_Settings = RefreshingMoltenMetal->M_Settings;
	// The component restarts the lifetime with this duration right after this call.
	M_LifeTimeDuration = RefreshingMoltenMetal->M_LifeTimeDuration;
	StopFireEffect();
	StartBurning();
}

void UMoltenMetalBehaviour::StartBurning()
{
	if (not GetIsValidTankMaster())
	{
		return;
	}
	StartFireEffect();
	// A connected client only shows the fire; damage and armour belong to the host.
	if (FRTSNetRole::GetIsConnectedClient(*M_TankMaster))
	{
		return;
	}
	M_RemainingDamage = M_Settings.TotalDamage;
	SetVehicleArmorMultiplier(M_Settings.ArmorMlt);
}

void UMoltenMetalBehaviour::SetVehicleArmorMultiplier(const float ArmorMultiplier) const
{
	UArmorCalculation* const ArmorCalculation = M_TankMaster->FindComponentByClass<UArmorCalculation>();
	// Not every vehicle has armour plates.
	if (IsValid(ArmorCalculation))
	{
		ArmorCalculation->SetTimedArmorMultiplier(ArmorMultiplier);
	}
}

void UMoltenMetalBehaviour::StartFireEffect()
{
	UWorld* const World = M_TankMaster->GetWorld();
	USkeletalMeshComponent* const TankMesh = M_TankMaster->GetTankMesh();
	if (not IsValid(World) || not IsValid(TankMesh))
	{
		return;
	}
	URTSFireSubsystem* const FireSubsystem = World->GetSubsystem<URTSFireSubsystem>();
	if (not IsValid(FireSubsystem))
	{
		return;
	}
	M_FireSubsystem = FireSubsystem;
	const FVector FireWorldLocation = M_TankMaster->GetActorTransform().TransformPositionNoScale(
		FVector(0.f, 0.f, MoltenMetalBehaviourConstants::FireHeightCm));
	const FVector RelativeOffset = TankMesh->GetComponentTransform().InverseTransformPosition(FireWorldLocation);
	M_FireHandle = FireSubsystem->SpawnFireAttachedToComponent(
		M_TankMaster.Get(), TankMesh, NAME_None, RelativeOffset, ERTSFireType::TankFire, M_LifeTimeDuration,
		FVector(MoltenMetalBehaviourConstants::FireScale), FRTSFireEffectParams());
}

void UMoltenMetalBehaviour::StopFireEffect()
{
	// The subsystem may already be gone when the world is torn down.
	if (M_FireHandle != INDEX_NONE && M_FireSubsystem.IsValid())
	{
		M_FireSubsystem->StopFireByHandle(M_FireHandle);
	}
	M_FireHandle = INDEX_NONE;
}

bool UMoltenMetalBehaviour::GetIsValidTankMaster() const
{
	if (M_TankMaster.IsValid())
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(this, "M_TankMaster", "GetIsValidTankMaster", this);
	return false;
}
