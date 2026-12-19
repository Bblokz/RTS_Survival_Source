// Copyright (C) Bas Blokzijl - All rights reserved.


#include "RTS_Survival/MasterObjects/HealthBase/HpCharacterObjectsMaster.h"
#include "RTS_Survival/Game/Net/Events/RTSNetClientDeaths.h"
#include "RTS_Survival/Game/Net/Events/RTSNetEventPlayers.h"
#include "RTS_Survival/Game/Net/Events/RTSNetEventNotes.h"

#include "GameFramework/GameState.h"
#include "RTS_Survival/Game/GameState/CPPGameState.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Weapons/CPPWeaponsMaster.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/RTSComponents/SelectionComponent.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Weapons/WeaponData/FRTSWeaponHelpers/FRTSWeaponHelpers.h"


// Sets default values
ACharacterObjectsMaster::ACharacterObjectsMaster(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	// Set this character to call Tick() every frame.  You can turn this off to improve performance if you don't need it.
	PrimaryActorTick.bCanEverTick = true;
}

void ACharacterObjectsMaster::TriggerDestroyActor(const ERTSDeathType DeathType)
{
	// A client decides no death: the host's death event ends the unit.
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		return;
	}
	UnitDies(DeathType);
}

void ACharacterObjectsMaster::TakeFatalDamage()
{
	if(not GetIsValidHealthComponent())
	{
		return;
	}
	FDamageEvent DamageEvent;
	DamageEvent.DamageTypeClass = FRTSWeaponHelpers::GetDamageTypeClass(ERTSDamageType::Kinetic);
	TakeDamage(HealthComponent->GetCurrentHealth()*100, DamageEvent, nullptr, nullptr);
}


void ACharacterObjectsMaster::PostInitializeComponents()
{
	Super::PostInitializeComponents();

	HealthComponent = FindComponentByClass<USquadUnitHealthComponent>();
	if (!IsValid(HealthComponent))
	{
		RTSFunctionLibrary::ReportNullErrorComponent(this,
		                                             " squad unit HealthComponent",
		                                             "ACharacterObjectsMaster::PostInitializeComponents");
	}
	RTSComponent = FindComponentByClass<URTSComponent>();
	if (!IsValid(RTSComponent))
	{
		RTSFunctionLibrary::ReportNullErrorComponent(this,
		                                             "RTSComponent",
		                                             "ACharacterObjectsMaster::PostInitializeComponents");
	}
	SelectionComponent = FindComponentByClass<USelectionComponent>();
	if (!IsValid(SelectionComponent))
	{
		RTSFunctionLibrary::ReportNullErrorComponent(this,
		                                             "SelectionComponent",
		                                             "ACharacterObjectsMaster::PostInitializeComponents");
	}
}

bool ACharacterObjectsMaster::GetIsValidRTSComponent() const
{
	if (IsValid(RTSComponent))
	{
		return true;
	}
	RTSFunctionLibrary::ReportNullErrorInitialisation(
		this,
		"RTSComponent",
		"ACharacterObjectsMaster::GetIsValidRTSComponent");
	return false;
}

bool ACharacterObjectsMaster::GetIsValidSelectionComponent() const
{
	if (IsValid(SelectionComponent))
	{
		return true;
	}
	RTSFunctionLibrary::ReportNullErrorInitialisation(
		this,
		"SelectionComponent",
		"ACharacterObjectsMaster::GetIsValidSelectionComponent");
	return false;
}

bool ACharacterObjectsMaster::GetIsSelected() const
{
	if (not GetIsValidSelectionComponent())
	{
		return false;
	}
	return SelectionComponent->GetIsSelected();
}

bool ACharacterObjectsMaster::GetIsValidHealthComponent() const
{
	if (IsValid(HealthComponent))
	{
		return true;
	}
	RTSFunctionLibrary::ReportNullErrorInitialisation(
		this,
		"HealthComponent",
		"ACharacterObjectsMaster::GetIsValidHealthComponent");
	return false;
}

float ACharacterObjectsMaster::TakeDamage(
	float DamageAmount,
	FDamageEvent const& DamageEvent,
	AController* EventInstigator,
	AActor* DamageCauser)
{
	if(not IsUnitAlive() || FRTSNetRole::GetIsConnectedClient(*this))
	{
		// Do not trigger kill on a dead unit.
		return 1.f;
	}
	if (IsValid(HealthComponent))
	{
		{
			QUICK_SCOPE_CYCLE_COUNTER(STAT_CharacterObjects_GotHitBlueprintEvent);
			GotHit(DamageEvent);
		}

		const ERTSDamageType RtsDamageType = FRTSWeaponHelpers::GetRTSDamageType(DamageEvent);
		bool bDiedOfDamage = false;
		{
			QUICK_SCOPE_CYCLE_COUNTER(STAT_CharacterObjects_HealthComponentTakeDamage);
			bDiedOfDamage = HealthComponent->TakeDamage(DamageAmount, RtsDamageType);
		}
		if (bDiedOfDamage)
		{
			const ERTSDeathType DeathType = FRTSWeaponHelpers::TranslateDamageIntoDeathType(RtsDamageType);
			UnitDies(DeathType);
			return 0.0;
		}
		return 1.0;
	}
	RTSFunctionLibrary::ReportNullErrorComponent(this,
	                                             "HealthComponent",
	                                             "ACharacterObjectsMaster::TakeDamage");
	return float();
}

void ACharacterObjectsMaster::OnHealthChanged(const EHealthLevel PercentageLeft, const bool bIsHealing)
{
	Bp_OnHealthChanged(PercentageLeft);
}

void ACharacterObjectsMaster::UnitDies(const ERTSDeathType DeathType)
{
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		return;
	}
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::GetIsNetworkedMatch(GetWorld()))
	{
		SetUnitDying();
	}
	FRTSNetDeathLook Look;
	Look.Flags = uint8(DeathType);
	FRTSNetEventNotes::NoteDeath(*this, Look);
	OnUnitDies.Broadcast();
	Destroy();
}

void ACharacterObjectsMaster::NetCopy_PlayDeath(const FRTSNetDeathLook&, const float)
{
	SetUnitDying();
	if (GetIsValidHealthComponent())
	{
		HealthComponent->MakeHealthBarInvisible();
	}
	SetActorEnableCollision(false);
	FRTSNetClientDeaths::EndActor(*this);
}

void ACharacterObjectsMaster::OnActorChannelOpen(FInBunch& InBunch, UNetConnection* Connection)
{
	Super::OnActorChannelOpen(InBunch, Connection);
	FRTSNetDeathLedger::RememberPawn(*this, Connection);
}

void ACharacterObjectsMaster::TornOff()
{
	Super::TornOff();
	FRTSNetDeathLedger::FinishTornOff(*this);
}
