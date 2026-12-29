// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDUnits.h"

#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "PDCrawler.h"
#include "PDCrawlerSquad.h"
#include "PDVehicle.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathGrowthSubsystem.h"
#include "RTS_Survival/Weapons/Projectile/Projectile.h"

bool PDUnits::GetIsOfGrowth(const AActor* const Actor)
{
	return IsValid(Actor) && (Actor->IsA<APDCrawler>() || Actor->IsA<APDVehicle>() || Actor->IsA<APDCrawlerSquad>());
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
