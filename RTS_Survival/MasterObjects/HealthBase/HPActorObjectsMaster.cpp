// Copyright (C) 2020-2025 Bas Blokzijl - All rights reserved.


#include "RTS_Survival/MasterObjects/HealthBase/HPActorObjectsMaster.h"
#include "RTS_Survival/Game/Net/Events/RTSNetEventPlayers.h"
#include "RTS_Survival/Game/Net/Events/RTSNetEventNotes.h"


#include "RTS_Survival/Collapse/FRTS_Collapse/FRTS_Collapse.h"
#include "RTS_Survival/Environment/DestructableEnvActor/WallChunkDamage/WallChunkDamageComponent.h"
#include "RTS_Survival/Environment/DestructableEnvActor/WallChunkDamage/WallHoleDamageComponent.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Weapons/CPPWeaponsMaster.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Weapons/WeaponData/FRTSWeaponHelpers/FRTSWeaponHelpers.h"

AHPActorObjectsMaster::AHPActorObjectsMaster(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer), HealthComponent(nullptr), RTSComponent(nullptr)
{
}

void AHPActorObjectsMaster::TakeFatalDamage()
{
	if(not GetIsValidHealthComponent())
	{
		return;
	}
	FDamageEvent DamageEvent;
	DamageEvent.DamageTypeClass = FRTSWeaponHelpers::GetDamageTypeClass(ERTSDamageType::Kinetic);
	TakeDamage(HealthComponent->GetCurrentHealth()*100, DamageEvent, nullptr, nullptr);
}

void AHPActorObjectsMaster::TriggerDestroyActor(const ERTSDeathType DeathType)
{
	// A client decides no death: the host's death event ends the unit.
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		return;
	}
	UnitDies(DeathType);
}

float AHPActorObjectsMaster::TakeDamage(
	float DamageAmount,
	FDamageEvent const& DamageEvent,
	AController* EventInstigator,
	AActor* DamageCauser)
{
	if (not IsUnitAlive() || FRTSNetRole::GetIsConnectedClient(*this))
	{
		// Do not trigger kill on a dead unit.
		return 1.f;
	}
	if (IsValid(HealthComponent))
	{
		GotHit(DamageEvent);

		const ERTSDamageType RtsDamageType = FRTSWeaponHelpers::GetRTSDamageType(DamageEvent);

		const float HealthBefore = HealthComponent->GetCurrentHealth();
		const bool bDies = HealthComponent->TakeDamage(DamageAmount, RtsDamageType);
		if (IsValid(M_WallHoleDamage))
		{
			M_WallHoleDamage->SetOwnerMaxHealth(HealthComponent->GetMaxHealth());
			M_WallHoleDamage->OnOwnerDamaged(HealthBefore - HealthComponent->GetCurrentHealth(), DamageEvent,
			                                 DamageCauser, HealthBefore, HealthComponent->GetCurrentHealth());
		}
		if (IsValid(M_WallChunkDamage))
		{
			M_WallChunkDamage->SetOwnerMaxHealth(HealthComponent->GetMaxHealth());
			M_WallChunkDamage->OnOwnerDamaged(HealthBefore - HealthComponent->GetCurrentHealth(), DamageEvent,
			                                  DamageCauser, HealthBefore, HealthComponent->GetCurrentHealth());
		}
		if (bDies)
		{
			const ERTSDeathType DeathType = FRTSWeaponHelpers::TranslateDamageIntoDeathType(RtsDamageType);
			UnitDies(DeathType);
			return 0.0;
		}
		return 1.0;
	}
	RTSFunctionLibrary::ReportNullErrorComponent(this,
	                                             "HealthComponent",
	                                             "AHPActorObjectsMaster::TakeDamage");
	return float();
}

void AHPActorObjectsMaster::OnHealthChanged(const EHealthLevel PercentageLeft, const bool bIsHealing)
{
	// Wall holes and chunks are not repaired here: this only fires at the health notify levels. They bind to the
	// health component's heal event themselves and close on every heal.
	Bp_OnHealthChanged(PercentageLeft, bIsHealing);
}

bool AHPActorObjectsMaster::GetIsValidHealthComponent() const
{
	if (IsValid(HealthComponent))
	{
		return true;
	}
	RTSFunctionLibrary::ReportError("No valid hp component for actor: " + GetName() +
		"AHPActorObjectsMaster::GetIsValidHealthComponent");
	return false;
}

bool AHPActorObjectsMaster::GetIsValidRTSComponent() const
{
	if (IsValid(RTSComponent))
	{
		return true;
	}
	RTSFunctionLibrary::ReportError("No valid RTS component for actor: " + GetName() +
		"AHPActorObjectsMaster::GetIsValidRTSComponent");
	return false;
}

void AHPActorObjectsMaster::PostInitializeComponents()
{
	Super::PostInitializeComponents();

	if (not bDoNotUseRTSComponent)
	{
		RTSComponent = FindComponentByClass<URTSComponent>();
		if (!IsValid(RTSComponent))
		{
			RTSFunctionLibrary::ReportNullErrorComponent(this, "RTSComponent ",
			                                             "AHPActorObjectsMaster::PostInitializeComponents");
		}
	}
	M_WallHoleDamage = FindComponentByClass<UWallHoleDamageComponent>();
	M_WallChunkDamage = FindComponentByClass<UWallChunkDamageComponent>();
	HealthComponent = FindComponentByClass<UHealthComponent>();
	if (!IsValid(HealthComponent))
	{
		RTSFunctionLibrary::ReportNullErrorComponent(this, "HealthComponent",
		                                             "AHPActorObjectsMaster::PostInitializeComponents");
	}
}

void AHPActorObjectsMaster::DestroyAndSpawnActors(const FDestroySpawnActorsParameters& SpawnParams,
                                                  FCollapseFX CollapseFX)
{
	FRTS_Collapse::OnDestroySpawnActors(this,
	                                    SpawnParams,
	                                    CollapseFX);
}

void AHPActorObjectsMaster::UnitDies(const ERTSDeathType DeathType)
{
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		return;
	}
	FRTSNetDeathLook Look;
	Look.Flags = uint8(DeathType);
	FRTSNetEventNotes::NoteDeath(*this, Look);
	SetUnitDying();
	OnUnitDies.Broadcast();
	Destroy();
}

void AHPActorObjectsMaster::NetCopy_PlayDeath(const FRTSNetDeathLook&, const float)
{
	SetUnitDying();
	if (GetIsValidHealthComponent())
	{
		HealthComponent->MakeHealthBarInvisible();
	}
	SetActorEnableCollision(false);
	FRTSNetClientDeaths::EndActor(*this);
}
