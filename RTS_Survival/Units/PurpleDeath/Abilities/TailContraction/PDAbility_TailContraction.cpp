// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDAbility_TailContraction.h"

#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "NavigationData.h"
#include "NavigationSystem.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Units/PurpleDeath/Abilities/Core/PDAbilitySubsystem.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDContactWeaponComponent.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDLatcher.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Units/Tanks/VehicleAvoidance/RTSVehicleAvoidanceSubsystem.h"
#include "RTS_Survival/Units/Tanks/VehicleAvoidance/RTSVehicleFootprint.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundConcurrency.h"
#include "Sound/SoundCue.h"

DEFINE_LOG_CATEGORY_STATIC(LogPDTailContraction, Log, All);

namespace PDAbilityTailContractionStatics
{
	// Beside its sting on the roof (30 a second for about half of the time): some seventeen seconds of riding at once.
	// Beside the burst of the Burster (400 on what it touches) it is the smaller of the two, and it lives.
	constexpr float PunchDamage = 250.f;
	// Beside the four seconds before it may leap again: not every leap ends in a punch.
	constexpr int32 CooldownSeconds = 25;

	// From the middle of the vehicle to where it lands. The leap off needs more time the further this is; see
	// PDLatcherStatics::LongestLandingSeconds.
	// An ordinary letting go lands 5.5 to 8.5 m out, just clear of the hull; a throw has to look further than that.
	constexpr float LeastThrowCm = 900.f;
	constexpr float MostThrowCm = 1300.f;
	constexpr float GapBetweenHullsCm = 450.f;
	// Further rings when the nearest one has no room.
	constexpr float ExtraRingCm = 150.f;
	constexpr int32 NumRings = 3;

	// Tight sideways, so that a place off the navmesh is not snapped far to another side of a wall.
	const FVector LandingNavExtent(60.f, 60.f, 400.f);
	// The vehicle itself may have cut a hole in the navmesh under it.
	const FVector PreyNavExtent(600.f, 600.f, 600.f);
	// A roof or a bridge above or below the vehicle is not where it is thrown.
	constexpr float MostGroundStepCm = 400.f;
	constexpr float MostHeightAboveGroundCm = 300.f;
}

TArray<FVector> PDAbilityTailContractionRules::GetThrowDirections(const FVector& Preferred)
{
	FVector Flat = FVector(Preferred.X, Preferred.Y, 0.f).GetSafeNormal();
	if (Flat.IsZero())
	{
		Flat = FVector::ForwardVector;
	}
	TArray<FVector> Directions;
	for (const float Degrees : {0.f, 45.f, -45.f, 90.f, -90.f, 135.f, -135.f, 180.f})
	{
		Directions.Add(Flat.RotateAngleAxis(Degrees, FVector::UpVector));
	}
	return Directions;
}

float PDAbilityTailContractionRules::GetThrowDistanceCm(const float PreyRadius, const float OwnRadius)
{
	using namespace PDAbilityTailContractionStatics;
	return FMath::Clamp(PreyRadius + OwnRadius + GapBetweenHullsCm, LeastThrowCm, MostThrowCm);
}

float PDAbilityTailContractionRules::GetPunchDamage()
{
	return PDAbilityTailContractionStatics::PunchDamage;
}

FText UPDAbility_TailContraction::GetDisplayName() const
{
	return NSLOCTEXT("PurpleDeath", "TailContractionName", "Tail Contraction");
}

FText UPDAbility_TailContraction::GetDescription() const
{
	return NSLOCTEXT("PurpleDeath", "TailContractionDescription",
	                 "While latched: one heavy punch through the roof that no armour stops. It throws the Latcher off.");
}

int32 UPDAbility_TailContraction::GetCooldownSeconds() const
{
	return PDAbilityTailContractionStatics::CooldownSeconds;
}

APDLatcher* UPDAbility_TailContraction::GetRidingLatcher() const
{
	APDLatcher* const Latcher = Cast<APDLatcher>(GetOwner());
	if (not IsValid(Latcher) || not Latcher->IsUnitAlive() || Latcher->GetLatch() != EPDLatch::Riding)
	{
		return nullptr;
	}
	ATankMaster* const Prey = Latcher->GetPrey();
	return IsValid(Prey) && Prey->IsUnitAlive() ? Latcher : nullptr;
}

bool UPDAbility_TailContraction::CanActivate(const FVector& /*Point*/, const AActor* /*Target*/) const
{
	return GetRidingLatcher() != nullptr;
}

bool UPDAbility_TailContraction::DoAbility(const FVector& /*Point*/, AActor* /*Target*/)
{
	APDLatcher* const Latcher = GetRidingLatcher();
	if (Latcher == nullptr || FRTSNetRole::GetIsConnectedClient(*Latcher) || not IsValid(Latcher->GetContactWeapon()))
	{
		return false;
	}
	ATankMaster* const Prey = Latcher->GetPrey();
	FVector Landing = FVector::ZeroVector;
	const bool bHasLanding = FindLandingPlace(*Latcher, *Prey, Landing);
	PlayPunch(*Latcher);
	// First off, so that a vehicle that blows up from the punch does not take it along.
	Latcher->ThrowOff();
	if (bHasLanding)
	{
		// The legs read where to come down when they push off, a moment from now.
		Latcher->SetActorLocation(Landing, false, nullptr, ETeleportType::ResetPhysics);
	}
	UE_LOG(LogPDTailContraction, Verbose, TEXT("PD_TAIL %s punches %s and lands at %s (found %d)"), *Latcher->GetName(),
	       *Prey->GetName(), *Latcher->GetActorLocation().ToCompactString(), bHasLanding ? 1 : 0);
	// May kill it; nothing below touches it.
	Latcher->GetContactWeapon()->HurtThroughArmor(*Prey, PDAbilityTailContractionStatics::PunchDamage);
	return true;
}

bool UPDAbility_TailContraction::FindLandingPlace(const APDLatcher& Latcher, const ATankMaster& Prey,
                                                  FVector& OutPlace) const
{
	using namespace PDAbilityTailContractionStatics;
	UWorld* const World = GetWorld();
	UNavigationSystemV1* const Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
	const URTSVehicleAvoidanceSubsystem* const Avoidance =
		IsValid(World) ? World->GetSubsystem<URTSVehicleAvoidanceSubsystem>() : nullptr;
	if (not IsValid(Navigation) || not IsValid(Avoidance))
	{
		return false;
	}
	const ANavigationData* const NavData =
		Navigation->GetNavDataForProps(Latcher.GetNavAgentPropertiesRef(), Prey.GetActorLocation());
	if (not IsValid(NavData))
	{
		return false;
	}
	const float OwnRadius = RTSVehicleFootprint::BuildFromChassisMesh(Latcher.GetTankMesh()).GetCornerRadius();
	const float PreyRadius = RTSVehicleFootprint::BuildFromChassisMesh(Prey.GetTankMesh()).GetCornerRadius();
	const float Distance = PDAbilityTailContractionRules::GetThrowDistanceCm(PreyRadius, OwnRadius);

	const FVector Centre = Prey.GetActorLocation();
	FNavLocation PreyGround;
	const bool bHasPreyGround = Navigation->ProjectPointToNavigation(Centre, PreyGround, PreyNavExtent, NavData);
	const float Height = bHasPreyGround
		                     ? FMath::Clamp(static_cast<float>(Centre.Z - PreyGround.Location.Z), 0.f, MostHeightAboveGroundCm)
		                     : 0.f;
	// The punch drives it back, the way its tail is.
	const TArray<FVector> Directions =
		PDAbilityTailContractionRules::GetThrowDirections(-Latcher.GetActorForwardVector());
	for (int32 Ring = 0; Ring < NumRings; ++Ring)
	{
		for (const FVector& Direction : Directions)
		{
			const FVector Candidate = Centre + Direction * (Distance + Ring * ExtraRingCm);
			FNavLocation Ground;
			if (not Navigation->ProjectPointToNavigation(Candidate, Ground, LandingNavExtent, NavData))
			{
				continue;
			}
			const FVector Place = Ground.Location + FVector(0.f, 0.f, Height);
			if (not Avoidance->GetIsLocationFreeForVehicle(Place, &Latcher)
				|| not Avoidance->GetIsFreeOfDriverlessVehicles(Place, OwnRadius, &Latcher))
			{
				continue;
			}
			// Not onto a patch of navmesh that nothing leads away from, such as a roof or a closed yard.
			if (bHasPreyGround && (FMath::Abs(Ground.Location.Z - PreyGround.Location.Z) > MostGroundStepCm
				|| not Navigation->TestPathSync(
					FPathFindingQuery(&Latcher, *NavData, PreyGround.Location, Ground.Location))))
			{
				continue;
			}
			OutPlace = Place;
			return true;
		}
	}
	return false;
}

void UPDAbility_TailContraction::PlayPunch(const APDLatcher& Latcher) const
{
	const USkeletalMeshComponent* const Mesh = Latcher.GetTankMesh();
	const FVector Place = IsValid(Mesh) && Mesh->DoesSocketExist(PunchSocket)
		                      ? Mesh->GetSocketLocation(PunchSocket)
		                      : Latcher.GetActorLocation();
	if (IsValid(PunchEffect))
	{
		UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, PunchEffect, Place);
	}
	const UPDContactWeaponComponent* const Weapon = Latcher.GetContactWeapon();
	if (not IsValid(Weapon))
	{
		return;
	}
	const FWeaponVFX& Vfx = Weapon->GetContactVfx();
	USoundBase* Sound = PunchSound;
	if (not IsValid(Sound))
	{
		Sound = Vfx.LaunchSound;
	}
	if (IsValid(Sound))
	{
		UGameplayStatics::PlaySoundAtLocation(this, Sound, Place, 1.f, 1.f, 0.f, Vfx.LaunchAttenuation,
		                                      Vfx.LaunchConcurrency);
	}
}

namespace
{
	const FPDAbilityRegistrar GRegisterPDTailContraction(
		[](const AActor& Actor) { return Actor.IsA<APDLatcher>(); },
		[]() -> UClass* { return UPDAbility_TailContraction::StaticClass(); });
}
