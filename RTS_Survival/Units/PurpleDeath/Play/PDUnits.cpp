// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDUnits.h"

#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "PDCrawler.h"
#include "PDCrawlerSquad.h"
#include "PDHuskSoldier.h"
#include "PDHuskSquad.h"
#include "PDVehicle.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathGrowthSubsystem.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Weapons/Projectile/Projectile.h"

bool PDUnits::GetIsCreature(const AActor* const Actor)
{
	return IsValid(Actor) && (Actor->IsA<APDCrawler>() || Actor->IsA<APDVehicle>() || Actor->IsA<APDCrawlerSquad>());
}

bool PDUnits::GetIsOfGrowth(const AActor* const Actor)
{
	if (not IsValid(Actor))
	{
		return false;
	}
	if (GetIsCreature(Actor) || Actor->IsA<APDHuskSoldier>() || Actor->IsA<APDHuskSquad>())
	{
		return true;
	}
	// The Husk Tank is a T-34 Blueprint with growth on it, so its class does not tell.
	const ATankMaster* const Tank = Cast<ATankMaster>(Actor);
	const URTSComponent* const Unit = IsValid(Tank) ? Tank->GetRTSComponent() : nullptr;
	return IsValid(Unit) && Unit->GetSubtypeAsTankSubtype() == ETankSubtype::Tank_PD_HuskTank;
}

FVector PDUnits::GetPushOfHit(const AActor& Unit, const AActor* const DamageCauser)
{
	if (not IsValid(DamageCauser))
	{
		return FVector::ZeroVector;
	}
	const FVector Flight = DamageCauser->IsA<AProjectile>() ? DamageCauser->GetVelocity().GetSafeNormal2D()
		                       : FVector::ZeroVector;
	return Flight.IsNearlyZero() ? (Unit.GetActorLocation() - DamageCauser->GetActorLocation()).GetSafeNormal2D()
		       : Flight;
}

bool PDUnits::GetStandsOnGrowth(const AActor& Actor)
{
	const UWorld* const World = Actor.GetWorld();
	const UPurpleDeathGrowthSubsystem* const Growth =
		IsValid(World) ? World->GetSubsystem<UPurpleDeathGrowthSubsystem>() : nullptr;
	return IsValid(Growth) && Growth->IsCovered(Actor.GetActorLocation());
}
