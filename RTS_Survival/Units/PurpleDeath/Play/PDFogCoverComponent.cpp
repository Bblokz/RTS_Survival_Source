// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDFogCoverComponent.h"

#include "Engine/World.h"
#include "PDSporeFog.h"
#include "PDUnitNumbers.h"
#include "RTS_Survival/FOWSystem/FowComponent/FowComp.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Weapons/HullWeaponComponent/HullWeaponComponent.h"
#include "RTS_Survival/Weapons/InfantryWeapon/InfantryWeaponMaster.h"
#include "RTS_Survival/Weapons/Turret/CPPTurretsMaster.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"

UPDFogCoverComponent::UPDFogCoverComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UPDFogCoverComponent::Cover(AActor& Unit)
{
	// The fog itself is there to be shot at, and what stands still behind walls needs no cover.
	if ((not Unit.IsA<ATankMaster>() && not Unit.IsA<ASquadUnit>()) || Unit.IsA<APDSporeFog>())
	{
		return;
	}
	UPDFogCoverComponent* Cover = Unit.FindComponentByClass<UPDFogCoverComponent>();
	if (Cover == nullptr)
	{
		Cover = NewObject<UPDFogCoverComponent>(&Unit);
		Cover->RegisterComponent();
	}
	Cover->WatchWeapons();
	Cover->HideNow();
}

bool UPDFogCoverComponent::GetIsGivenAway() const
{
	const UWorld* const World = GetWorld();
	return World != nullptr && World->GetTimeSeconds() < M_SeenUntil;
}

void UPDFogCoverComponent::HideNow() const
{
	UFowComp* const Fow = GetOwner()->FindComponentByClass<UFowComp>();
	const UWorld* const World = GetWorld();
	if (not IsValid(Fow) || World == nullptr || GetIsGivenAway())
	{
		return;
	}
	Fow->SetHiddenFromHostilesUntil(World->GetTimeSeconds() + PDUnitNumbers::SporeFog::HideSeconds);
}

void UPDFogCoverComponent::GiveAway()
{
	const UWorld* const World = GetWorld();
	if (World == nullptr)
	{
		return;
	}
	M_SeenUntil = World->GetTimeSeconds() + PDUnitNumbers::SporeFog::SeenAfterShotSeconds;
	UFowComp* const Fow = GetOwner()->FindComponentByClass<UFowComp>();
	if (IsValid(Fow))
	{
		constexpr double Now = 0.0;
		Fow->SetHiddenFromHostilesUntil(Now);
	}
}

void UPDFogCoverComponent::WatchWeapons()
{
	if (const ASquadUnit* const Soldier = Cast<ASquadUnit>(GetOwner()))
	{
		AInfantryWeaponMaster* const Weapon = Soldier->GetInfantryWeapon();
		if (IsValid(Weapon))
		{
			Watch(Weapon->GetWeapons());
		}
		return;
	}
	const ATankMaster* const Vehicle = Cast<ATankMaster>(GetOwner());
	if (Vehicle == nullptr)
	{
		return;
	}
	for (ACPPTurretsMaster* const Turret : Vehicle->GetTurrets())
	{
		if (IsValid(Turret))
		{
			Watch(Turret->GetWeapons());
		}
	}
	for (UHullWeaponComponent* const HullWeapon : Vehicle->GetHullWeapons())
	{
		if (IsValid(HullWeapon))
		{
			Watch(HullWeapon->GetWeapons());
		}
	}
}

void UPDFogCoverComponent::Watch(const TArray<UWeaponState*>& Weapons)
{
	for (UWeaponState* const Weapon : Weapons)
	{
		if (IsValid(Weapon) && not Weapon->OnMagConsumed.IsBoundToObject(this))
		{
			Weapon->OnMagConsumed.AddUObject(this, &UPDFogCoverComponent::OnMagChanged, TWeakObjectPtr<UWeaponState>(Weapon));
		}
	}
}

void UPDFogCoverComponent::OnMagChanged(const int32 Remaining, const TWeakObjectPtr<UWeaponState> Weapon)
{
	// It also tells of a full magazine when the reload is done.
	if (not Weapon.IsValid() || Remaining >= Weapon->GetRawWeaponData().MagCapacity)
	{
		return;
	}
	const ASquadUnit* const Soldier = Cast<ASquadUnit>(GetOwner());
	const ASquadController* const Squad = Soldier != nullptr ? Soldier->GetSquadControllerChecked().Get() : nullptr;
	if (not IsValid(Squad))
	{
		GiveAway();
		return;
	}
	for (const ASquadUnit* const Comrade : Squad->GetSquadUnitsForNetRoster())
	{
		UPDFogCoverComponent* const Cover = IsValid(Comrade) ? Comrade->FindComponentByClass<UPDFogCoverComponent>() : nullptr;
		if (Cover != nullptr)
		{
			Cover->GiveAway();
		}
	}
}
