// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDLasher.h"

#include "Components/SkeletalMeshComponent.h"
#include "PDWormNumbers.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Units/PurpleDeath/Legs/PDWormAnimInstance.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDUnits.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Weapons/WeaponData/FRTSWeaponHelpers/FRTSWeaponHelpers.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"

DEFINE_LOG_CATEGORY_STATIC(LogPDLasher, Log, All);

namespace PDLasherStatics
{
	constexpr float CheckSeconds = 0.1f;
	// The unit rides this high over the origin of the vehicle, so that its shapes and health bar are at the coils.
	constexpr float RideHeightCm = 160.f;
	// The body needs about this long to wind itself round a tank.
	constexpr float CoilSeconds = 2.f;
	// The stylet counts as in the roof from this depth on.
	constexpr float InRoofDepth = 0.8f;
	// Longer than the body ever takes until its first stab, and between two.
	constexpr float LatestFirstStabSeconds = 8.f;
	constexpr float LatestNextStabSeconds = 2.f * PDWormNumbers::Lasher::StabSecondsBetween;
}

APDLasher::APDLasher(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
}

FPDHull APDLasher::GetHull() const
{
	using namespace PDWormNumbers::Lasher;
	return {ETankSubtype::Tank_PD_Lasher, ArmorFront, ArmorSide, ArmorRear};
}

FPDWormBite APDLasher::GetBiteNumbers() const
{
	using namespace PDWormNumbers::Lasher;
	FPDWormBite Numbers;
	Numbers.Weapon = TEXT("PD_LasherStylet");
	Numbers.ReachCm = CoilReachCm;
	Numbers.WindUpSeconds = StrikeSeconds * UPDWormAnimInstance::GetStrikeHitFraction();
	return Numbers;
}

float APDLasher::GetHuntRange() const
{
	return PDWormNumbers::Lasher::HuntRangeCm;
}

void APDLasher::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ReleasePrey();
	Super::EndPlay(EndPlayReason);
}

bool APDLasher::GetIsPrey(AActor& Target) const
{
	ATankMaster* const Vehicle = Cast<ATankMaster>(&Target);
	if (Vehicle == nullptr || not Vehicle->IsUnitAlive() || not Vehicle->GetIsOnGround() || Vehicle->GetIsSwallowed()
		|| Vehicle->GetAttachParentActor() != nullptr || PDUnits::GetIsOfGrowth(Vehicle))
	{
		return false;
	}
	TArray<AActor*> Riders;
	Vehicle->GetAttachedActors(Riders);
	return not Riders.ContainsByPredicate([this](const AActor* const Rider)
	{
		return Rider != this && IsValid(Rider) && Rider->IsA<APDVehicle>();
	});
}

bool APDLasher::GetIsPreyAlive() const
{
	return M_Prey.IsValid() && M_Prey->IsUnitAlive() && not M_Prey->GetIsSwallowed()
		&& not M_Prey->IsActorBeingDestroyed();
}

void APDLasher::Tick(const float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (not IsUnitAlive() || not IsValid(Bite) || not IsValid(GetWormBody()))
	{
		return;
	}
	if (M_Hold != EPDLasherHold::Free && not FRTSNetRole::GetIsConnectedClient(*this))
	{
		TickHolding(DeltaSeconds);
		return;
	}
	M_SecondsToCoil -= DeltaSeconds;
	M_SecondsToCheck -= DeltaSeconds;
	if (M_SecondsToCheck > 0.f)
	{
		return;
	}
	M_SecondsToCheck = PDLasherStatics::CheckSeconds;
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		TickGuest();
		return;
	}
	TickFree();
}

void APDLasher::TickFree()
{
	AActor* const Target = Bite->GetPreyBeside();
	const bool bCoils = IsValid(Target) && M_SecondsToCoil <= 0.f && GetIsPrey(*Target);
	Bite->SetHoldsBack(bCoils || not GetWormBody()->GetIsRaised());
	if (bCoils && GetMayStartFight())
	{
		StartHold(*CastChecked<ATankMaster>(Target));
		return;
	}
	if (IsValid(Target) && not bCoils && GetMayStartFight())
	{
		RaiseBeside(*Target);
	}
}

void APDLasher::OnBiteStrikes(const FVector& WorldTarget)
{
	PlayStrike(WorldTarget, PDWormNumbers::Lasher::StrikeSeconds);
}

void APDLasher::StartHold(ATankMaster& Prey)
{
	UPDWormAnimInstance* const Body = GetWormBody();
	if (not Body->StartCoil(&Prey))
	{
		// It is still busy, or this one has no hull to wind round: it stabs it from the ground and tries again later.
		M_SecondsToCoil = PDWormNumbers::Lasher::SecondsBetweenCoils;
		UE_LOG(LogPDLasher, Verbose, TEXT("PD_LASHER %s finds no hold on %s"), *GetName(), *Prey.GetName());
		return;
	}
	UE_LOG(LogPDLasher, Verbose, TEXT("PD_LASHER %s coils round %s"), *GetName(), *Prey.GetName());
	M_Prey = &Prey;
	M_Hold = EPDLasherHold::Coiling;
	M_SecondsInHold = 0.f;
	M_SecondsToStabAnyway = PDLasherStatics::LatestFirstStabSeconds;
	bM_StyletIsIn = false;
	Bite->CancelBite();
	Bite->SetHoldsBack(true);
	// The unit starts from where it is and moves onto the vehicle while the body winds itself round it.
	const FTransform Here = GetActorTransform();
	const FTransform There = Prey.GetActorTransform();
	M_PlaceBefore = Here.GetRelativeTransform(There);
	M_PlaceOnPrey = FTransform(M_PlaceBefore.GetRotation(), FVector::UpVector * PDLasherStatics::RideHeightCm,
		M_PlaceBefore.GetScale3D());
	MountVehicle(Prey, Here);
	constexpr float NoMovement = 0.f;
	Prey.SetMobilityRestriction(this, NoMovement, NoMovement, NoMovement);
	HoldPreyWeapons(Prey);
}

void APDLasher::HoldPreyWeapons(ATankMaster& Prey)
{
	for (UWeaponState* const Weapon : FRTSWeaponHelpers::GetWeaponsMountedOnTank(&Prey))
	{
		if (IsValid(Weapon))
		{
			Weapon->SetModuleFireRestriction(this, true);
			M_HeldWeapons.Add(Weapon);
		}
	}
}

void APDLasher::ReleasePrey()
{
	for (const TWeakObjectPtr<UWeaponState>& Weapon : M_HeldWeapons)
	{
		if (Weapon.IsValid())
		{
			Weapon->SetModuleFireRestriction(this, false);
		}
	}
	M_HeldWeapons.Reset();
	if (M_Prey.IsValid())
	{
		M_Prey->ClearMobilityRestriction(this);
	}
	M_Prey.Reset();
}

void APDLasher::TickHolding(const float DeltaSeconds)
{
	const AActor* const Target = Bite->GetCurrentTargetActor();
	const bool bHasOtherTarget = IsValid(Target) && Target != M_Prey.Get();
	if (not GetIsPreyAlive() || bHasOtherTarget || GetAttachParentActor() != M_Prey.Get())
	{
		LetGo(false);
		return;
	}
	M_SecondsInHold += DeltaSeconds;
	if (M_Hold == EPDLasherHold::Coiling)
	{
		const float Share = FMath::Clamp(M_SecondsInHold / PDLasherStatics::CoilSeconds, 0.f, 1.f);
		SetActorRelativeLocation(FMath::Lerp(M_PlaceBefore.GetLocation(), M_PlaceOnPrey.GetLocation(),
			FMath::SmoothStep(0.f, 1.f, Share)));
		M_Hold = Share >= 1.f ? EPDLasherHold::Coiled : EPDLasherHold::Coiling;
	}
	UpdateStab(DeltaSeconds);
}

void APDLasher::UpdateStab(const float DeltaSeconds)
{
	const bool bWasIn = bM_StyletIsIn;
	bM_StyletIsIn = GetWormBody()->GetStyletDepth() > PDLasherStatics::InRoofDepth;
	M_SecondsToStabAnyway -= DeltaSeconds;
	if ((bM_StyletIsIn && not bWasIn) || M_SecondsToStabAnyway <= 0.f)
	{
		M_SecondsToStabAnyway = PDLasherStatics::LatestNextStabSeconds;
		StabRoof();
	}
}

void APDLasher::StabRoof()
{
	UE_LOG(LogPDLasher, Verbose, TEXT("PD_LASHER %s stabs %s, stylet %s"), *GetName(), *GetNameSafe(M_Prey.Get()),
	       bM_StyletIsIn ? TEXT("in") : TEXT("not in"));
	// May kill it; the next tick then lets go.
	Bite->HurtThroughArmor(*M_Prey, PDWormNumbers::Lasher::RoofStabDamage);
}

void APDLasher::LetGo(const bool bDead)
{
	if (M_Hold == EPDLasherHold::Free)
	{
		return;
	}
	UE_LOG(LogPDLasher, Verbose, TEXT("PD_LASHER %s lets go of %s"), *GetName(), *GetNameSafe(M_Prey.Get()));
	ReleasePrey();
	M_Hold = EPDLasherHold::Free;
	M_SecondsToCoil = PDWormNumbers::Lasher::SecondsBetweenCoils;
	// First the unit, so that the body knows where to crawl.
	DismountVehicle(bDead);
	if (UPDWormAnimInstance* const Body = GetWormBody(); IsValid(Body) && not bDead)
	{
		Body->StopCoil();
	}
}

void APDLasher::OnCommandExecutionStarting(const EAbilityID AbilityStarting)
{
	// An attack on the same vehicle changes nothing; one on another target is seen by TickHolding.
	if (AbilityStarting != EAbilityID::IdAttack && not FRTSNetRole::GetIsConnectedClient(*this))
	{
		LetGo(false);
	}
	Super::OnCommandExecutionStarting(AbilityStarting);
}

void APDLasher::UnitDies(const ERTSDeathType DeathType)
{
	if (IsUnitAlive() && not FRTSNetRole::GetIsConnectedClient(*this))
	{
		LetGo(true);
	}
	Super::UnitDies(DeathType);
}

void APDLasher::TickGuest()
{
	UPDWormAnimInstance* const Body = GetWormBody();
	ATankMaster* const Carrier = Cast<ATankMaster>(GetAttachParentActor());
	if (Carrier == M_Prey.Get())
	{
		return;
	}
	if (M_Prey.IsValid() || Carrier == nullptr)
	{
		Body->StopCoil();
		M_Prey.Reset();
		return;
	}
	if (Body->StartCoil(Carrier))
	{
		M_Prey = Carrier;
	}
}
