// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailCannonReceiver.h"

#include "GameFramework/Actor.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailAmmoComponent.h"
#include "ShieldRailMagazineSettings.h"

UShieldRailAmmoComponent* UShieldRailCannonReceiver::GetAmmo() const
{
	return IsValid(GetOwner()) ? GetOwner()->FindComponentByClass<UShieldRailAmmoComponent>() : nullptr;
}

bool UShieldRailCannonReceiver::GetWantsShells(const EShieldRailShellKind Kind) const
{
	const UShieldRailAmmoComponent* Ammo = GetAmmo();
	if (not IsValid(Ammo) || not Super::GetWantsShells(Kind))
	{
		return false;
	}
	// A cart that comes too late loses its turn, and the car of the gun brings the ammunition.
	return bM_IsCartComing ? Ammo->GetIsReserved() : Ammo->GetCanReserve();
}

bool UShieldRailCannonReceiver::GetWantsShellsSoon(const EShieldRailShellKind Kind) const
{
	const UShieldRailAmmoComponent* Ammo = GetAmmo();
	return IsValid(Ammo) && IsValid(Ammo->GetCar()) && not Ammo->GetCanReserve() && Super::GetWantsShells(Kind);
}

TOptional<FVector> UShieldRailCannonReceiver::FindUnloadPlace(
	const UShieldRailTrafficComponent& Traffic, const double ReachCentimetres) const
{
	const UShieldRailAmmoComponent* Ammo = GetAmmo();
	return IsValid(Ammo) && Ammo->GetIsDeadEndFree() ? Ammo->FindPlaceAtGun() : TOptional<FVector>();
}

void UShieldRailCannonReceiver::SetIsCartComing(const bool bIsComing)
{
	UShieldRailAmmoComponent* Ammo = GetAmmo();
	if (not IsValid(Ammo))
	{
		return;
	}
	bM_IsCartComing = bIsComing;
	if (bIsComing)
	{
		(void)Ammo->TryReserve(GetDefault<UShieldRailMagazineSettings>()->CannonWaitSeconds);
		return;
	}
	Ammo->EndReservation();
}

void UShieldRailCannonReceiver::Receive(const EShieldRailShellKind Kind)
{
	Super::Receive(Kind);
	if (UShieldRailAmmoComponent* Ammo = GetAmmo())
	{
		Ammo->TakeDelivery();
	}
}
