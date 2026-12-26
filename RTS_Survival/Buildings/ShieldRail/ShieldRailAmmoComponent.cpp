// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailAmmoComponent.h"

// The weapon headers are not self-contained: these engine types must come first.
#include "GameFramework/DamageType.h"
#include "Sound/SoundBase.h"

#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"
#include "ShieldRailBase.h"
#include "ShieldRailBuildings.h"
#include "ShieldRailCar.h"
#include "ShieldRailSettings.h"
#include "ShieldRailSpur.h"
#include "ShieldRailTrafficComponent.h"
#include "TimerManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogShieldRailAmmo, Log, All);

namespace ShieldRailAmmoPrivate
{
	constexpr float ThinkSeconds = 0.25f;
	// Its own car is past the junction with the loop and out of the way.
	constexpr double FarFromGun = 3000.0;
	// The car is on the straight track to the gun here.
	constexpr double TurnLoadDistance = 500.0;
}

UShieldRailAmmoComponent* UShieldRailAmmoComponent::FindOrAdd(
	AActor& Building, AShieldRailBase& Base, const int32 RegionId)
{
	UShieldRailAmmoComponent* Ammo = Building.FindComponentByClass<UShieldRailAmmoComponent>();
	if (not IsValid(Ammo))
	{
		Ammo = NewObject<UShieldRailAmmoComponent>(&Building);
		Ammo->RegisterComponent();
		Building.AddInstanceComponent(Ammo);
	}
	Ammo->M_Base = &Base;
	Ammo->M_RegionId = RegionId;
	return Ammo;
}

void UShieldRailAmmoComponent::BeginPlay()
{
	Super::BeginPlay();
	if (not FRTSNetRole::GetIsConnectedClient(*this))
	{
		GetWorld()->GetTimerManager().SetTimer(
			M_ThinkTimer, this, &UShieldRailAmmoComponent::Think, ShieldRailAmmoPrivate::ThinkSeconds, true);
	}
}

void UShieldRailAmmoComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (IsValid(GetWorld()))
	{
		GetWorld()->GetTimerManager().ClearTimer(M_ThinkTimer);
	}
	RetireCar();
	Super::EndPlay(EndPlayReason);
}

void UShieldRailAmmoComponent::RetireCar()
{
	if (AShieldRailCar* Car = M_Car.Get())
	{
		Car->SetIsLoaded(false);
		Car->Retire();
	}
	M_Car.Reset();
}

TArray<UWeaponState*> UShieldRailAmmoComponent::GetWeapons() const
{
	const ABuildingExpansion* Building = Cast<ABuildingExpansion>(GetOwner());
	return IsValid(Building) ? Building->GetAllWeapons() : TArray<UWeaponState*>();
}

const FShieldRailRegion* UShieldRailAmmoComponent::FindRegion() const
{
	const AShieldRailBase* Base = M_Base.Get();
	const FShieldRailPlatform* Platform = IsValid(Base) ? Base->GetState().FindPlatform(M_RegionId) : nullptr;
	return Platform == nullptr ? nullptr : &Platform->Region;
}

UShieldRailTrafficComponent* UShieldRailAmmoComponent::GetTraffic() const
{
	const AShieldRailBase* Base = M_Base.Get();
	return IsValid(Base) ? Base->GetTraffic() : nullptr;
}

bool UShieldRailAmmoComponent::GetIsGunStanding() const
{
	ABuildingExpansion* Building = Cast<ABuildingExpansion>(GetOwner());
	return RTSFunctionLibrary::RTSIsValid(Building) && Building->GetIsStanding();
}

bool UShieldRailAmmoComponent::GetNeedsAmmo() const
{
	return GetWeapons().ContainsByPredicate([this](UWeaponState* Weapon)
	{
		return Weapon->GetCurrentMagCapacity() <= 0 && not M_ToServe.Contains(Weapon);
	});
}

bool UShieldRailAmmoComponent::GetIsReserved() const
{
	return IsValid(GetWorld()) && GetWorld()->GetTimeSeconds() < M_ReservedUntil;
}

bool UShieldRailAmmoComponent::GetCanReserve() const
{
	const bool bIsCarFree = M_Step == EShieldRailAmmoStep::Waiting || M_Step == EShieldRailAmmoStep::ToHQ ||
		M_Step == EShieldRailAmmoStep::Loading;
	return bIsCarFree && M_Car.IsValid() && M_ToServe.IsEmpty() && GetIsGunStanding();
}

bool UShieldRailAmmoComponent::TryReserve(const double Seconds)
{
	if (not GetIsReserved() && not GetCanReserve())
	{
		return false;
	}
	M_ReservedUntil = GetWorld()->GetTimeSeconds() + Seconds;
	return true;
}

void UShieldRailAmmoComponent::EndReservation()
{
	M_ReservedUntil = 0.0;
}

bool UShieldRailAmmoComponent::GetIsDeadEndFree() const
{
	const TOptional<FVector> Place = FindPlaceAtGun();
	const bool bIsAway = M_Step == EShieldRailAmmoStep::ToHQ || M_Step == EShieldRailAmmoStep::Loading;
	return bIsAway && Place.IsSet() && M_Car.IsValid() &&
		FVector::Dist2D(M_Car->GetActorLocation(), Place.GetValue()) > ShieldRailAmmoPrivate::FarFromGun;
}

TOptional<FVector> UShieldRailAmmoComponent::FindPlaceAtGun() const
{
	const FShieldRailRegion* Region = FindRegion();
	return Region == nullptr
		       ? TOptional<FVector>()
		       : FVector(ShieldRailSpur::GetCarPlace(*Region), GetOwner()->GetActorLocation().Z);
}

void UShieldRailAmmoComponent::TakeDelivery()
{
	++M_DeliveryCount;
	AddWeaponsToServe();
	ReloadServedWeapons();
}

void UShieldRailAmmoComponent::SetStep(const EShieldRailAmmoStep Step)
{
	M_Step = Step;
	UE_LOG(LogShieldRailAmmo, Log, TEXT("SHIELD_RAIL_AMMO building=%s step=%s deliveries=%d"), *GetOwner()->GetName(),
	       *StaticEnum<EShieldRailAmmoStep>()->GetNameStringByValue(static_cast<int64>(Step)), M_DeliveryCount);
}

void UShieldRailAmmoComponent::Think()
{
	KeepWeaponsWaiting();
	ReloadServedWeapons();
	const FShieldRailRegion* Region = FindRegion();
	UShieldRailTrafficComponent* Traffic = GetTraffic();
	if (Region == nullptr || not IsValid(Traffic) || not RTSFunctionLibrary::RTSIsValid(GetOwner()))
	{
		RetireCar();
		return;
	}
	const FVector PlaceAtGun(ShieldRailSpur::GetCarPlace(*Region), GetOwner()->GetActorLocation().Z);
	if (GetIsGunStanding() && KeepCar(*Traffic, PlaceAtGun))
	{
		ThinkStep(*Traffic, PlaceAtGun);
	}
}

void UShieldRailAmmoComponent::KeepWeaponsWaiting()
{
	for (UWeaponState* Weapon : GetWeapons())
	{
		if (not M_Known.Contains(Weapon))
		{
			M_Known.Add(Weapon);
			Weapon->OnMagConsumed.AddUObject(
				this, &UShieldRailAmmoComponent::OnMagazineChanged, TWeakObjectPtr<UWeaponState>(Weapon));
		}
		// A reload that runs goes on; only the next one waits.
		Weapon->SetModuleReloadRestriction(this, not M_ToServe.Contains(Weapon));
	}
}

bool UShieldRailAmmoComponent::KeepCar(UShieldRailTrafficComponent& Traffic, const FVector& PlaceAtGun)
{
	if (M_Car.IsValid())
	{
		return true;
	}
	AShieldRailCar* Car = Traffic.AddAmmoCar(GetDefault<UShieldRailSettings>()->AmmoCar);
	if (not IsValid(Car))
	{
		return false;
	}
	M_Car = Car;
	M_ToServe.Reset();
	const ABuildingExpansion* Building = Cast<ABuildingExpansion>(GetOwner());
	const FShieldRailBuilding* Design = ShieldRailBuildings::Find(Building->GetBuildingExpansionType());
	Car->SetLoadMesh(Design == nullptr ? nullptr : LoadObject<UStaticMesh>(nullptr, *Design->GetLoadPath()));
	Car->SetIsLoaded(GetNeedsAmmo());
	Traffic.OrderCar(*Car, PlaceAtGun);
	SetStep(EShieldRailAmmoStep::ToGun);
	return true;
}

void UShieldRailAmmoComponent::SendForAmmo(UShieldRailTrafficComponent& Traffic)
{
	const double Reach = GetDefault<UShieldRailSettings>()->AmmoLoadingReachMetres * 100.0;
	if (const TOptional<FVector> Place = Traffic.FindLoadingPlace(Reach))
	{
		Traffic.OrderCar(*M_Car, Place.GetValue());
		SetStep(EShieldRailAmmoStep::ToHQ);
	}
}

void UShieldRailAmmoComponent::ThinkStep(UShieldRailTrafficComponent& Traffic, const FVector& PlaceAtGun)
{
	AShieldRailCar& Car = *M_Car;
	const double Now = GetWorld()->GetTimeSeconds();
	switch (M_Step)
	{
	case EShieldRailAmmoStep::Waiting:
		if (GetNeedsAmmo() || GetIsReserved())
		{
			SendForAmmo(Traffic);
		}
		return;
	case EShieldRailAmmoStep::ToHQ:
		if (Traffic.GetHasArrived(Car))
		{
			M_StepEndsAt = Now + GetDefault<UShieldRailSettings>()->AmmoLoadSeconds;
			SetStep(EShieldRailAmmoStep::Loading);
		}
		return;
	case EShieldRailAmmoStep::Loading:
		if (Now >= M_StepEndsAt)
		{
			Car.SetIsLoaded(true);
		}
		if (Now >= M_StepEndsAt && not GetIsReserved())
		{
			Traffic.OrderCar(Car, PlaceAtGun);
			SetStep(EShieldRailAmmoStep::ToGun);
		}
		return;
	case EShieldRailAmmoStep::ToGun:
		if (FVector::Dist2D(Car.GetActorLocation(), PlaceAtGun) < ShieldRailAmmoPrivate::TurnLoadDistance)
		{
			Car.SetIsLoadTurned((Car.GetActorForwardVector() | GetOwner()->GetActorForwardVector()) < 0.0);
		}
		if (Traffic.GetHasArrived(Car))
		{
			UE_LOG(LogShieldRailAmmo, Log, TEXT("SHIELD_RAIL_AMMO building=%s car_along=%.2f"), *GetOwner()->GetName(),
			       Car.GetActorForwardVector() | GetOwner()->GetActorForwardVector());
			Car.GetIsLoaded() ? StartUnloading() : SetStep(EShieldRailAmmoStep::Waiting);
		}
		return;
	case EShieldRailAmmoStep::Unloading:
		if (Now >= M_StepEndsAt)
		{
			Car.SetIsLoaded(false);
		}
		ServeWeapons();
	}
}

void UShieldRailAmmoComponent::StartUnloading()
{
	++M_DeliveryCount;
	M_StepEndsAt = GetWorld()->GetTimeSeconds() + GetDefault<UShieldRailSettings>()->AmmoLiftSeconds;
	SetStep(EShieldRailAmmoStep::Unloading);
	AddWeaponsToServe();
	ServeWeapons();
}

void UShieldRailAmmoComponent::AddWeaponsToServe()
{
	for (UWeaponState* Weapon : GetWeapons())
	{
		if (Weapon->GetCurrentMagCapacity() < Weapon->GetRawWeaponData().MagCapacity)
		{
			M_ToServe.Add(Weapon);
		}
	}
}

void UShieldRailAmmoComponent::ReloadServedWeapons()
{
	// A weapon that is gone, such as one that was swapped for another, needs nothing.
	const TArray<UWeaponState*> Weapons = GetWeapons();
	for (auto It = M_ToServe.CreateIterator(); It; ++It)
	{
		UWeaponState* Weapon = It->Get();
		if (not Weapons.Contains(Weapon))
		{
			It.RemoveCurrent();
			continue;
		}
		Weapon->SetModuleReloadRestriction(this, false);
		Weapon->StartReloadWhenNotFull();
	}
}

void UShieldRailAmmoComponent::ServeWeapons()
{
	ReloadServedWeapons();
	if (M_ToServe.IsEmpty())
	{
		M_Car->SetIsLoaded(false);
		SetStep(EShieldRailAmmoStep::Waiting);
	}
}

void UShieldRailAmmoComponent::OnMagazineChanged(const int32 Rounds, const TWeakObjectPtr<UWeaponState> Weapon)
{
	if (not Weapon.IsValid() || Rounds < Weapon->GetRawWeaponData().MagCapacity || M_ToServe.Remove(Weapon) == 0)
	{
		return;
	}
	Weapon->SetModuleReloadRestriction(this, true);
}
