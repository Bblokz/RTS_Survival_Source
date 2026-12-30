// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WeaponStateSting.h"

#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "PDPoisonSubsystem.h"
#include "PDReach.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponOwner/WeaponOwner.h"

DEFINE_LOG_CATEGORY_STATIC(LogPDSting, Log, All);

namespace WeaponStateStingStatics
{
	// How far the trace goes on behind the surface it aims at.
	constexpr float DepthBehindSurfaceCm = 60.f;
	// The owner measured the reach a moment ago; the soldier may have moved this far since.
	constexpr float SoldierMovedCm = 150.f;

	/** @return The living soldier that was hit, also when the hit is on something he carries; else null. */
	ASquadUnit* FindSoldier(const FHitResult& Hit)
	{
		AActor* const HitActor = Hit.GetActor();
		if (not IsValid(HitActor))
		{
			return nullptr;
		}
		for (AActor* const Candidate : {HitActor, HitActor->GetParentActor(), HitActor->GetAttachParentActor()})
		{
			ASquadUnit* const Soldier = Cast<ASquadUnit>(Candidate);
			if (IsValid(Soldier) && Soldier->IsUnitAlive())
			{
				return Soldier;
			}
		}
		return nullptr;
	}
}

void UWeaponStateSting::SetPoison(const float DamagePerSecond, const float Seconds)
{
	M_PoisonDamagePerSecond = DamagePerSecond;
	M_PoisonSeconds = Seconds;
}

void UWeaponStateSting::HurtThroughArmor(AActor& Target, const float Damage)
{
	if (FluxDamageHitActor_DidActorDie(&Target, Damage))
	{
		OnActorKilled(&Target);
	}
}

void UWeaponStateSting::FireWeaponSystem()
{
	if (not bM_ReplayingRound && FRTSNetRole::BlockClientFire(World))
	{
		return;
	}
	if (not IsValid(World) || not IsValid(WeaponOwner.GetObject()) || not IsValid(MeshComponent))
	{
		return;
	}
	const FVector Start = GetStabStart();
	const FVector Goal = GetStabGoal(Start);
	OnStab.ExecuteIfBound(Goal);

	const FVector Direction = (Goal - Start).GetSafeNormal(UE_SMALL_NUMBER, MeshComponent->GetForwardVector());
	const FVector End = Goal + Direction * WeaponStateStingStatics::DepthBehindSurfaceCm;
	FCollisionQueryParams Params(FName(TEXT("StingStab")), false, MeshComponent->GetOwner());
	Params.bReturnPhysicalMaterial = true;
	AppendIgnoredActorsToQuery(Params);

	FHitResult Hit;
	const bool bHasHit = World->LineTraceSingleByChannel(Hit, Start, End, TraceChannel, Params)
		|| TryMakeHitOnSoldier(Start, Goal, Hit);
	UE_LOG(LogPDSting, Verbose, TEXT("PD_STAB %s from %s to %s hits %s %s"), *GetNameSafe(MeshComponent->GetOwner()),
	       *Start.ToCompactString(), *Goal.ToCompactString(), *GetNameSafe(Hit.GetActor()), *GetNameSafe(Hit.GetComponent()));
	if (not bHasHit)
	{
		return;
	}
	// It is pressed on the plate square, from whatever side the creature came: a stab does not slide off like a shell.
	Hit.ImpactNormal = -Direction;
	FTraceDatum Datum;
	Datum.OutHits.Add(Hit);
	OnAsyncTraceComplete(Datum, World->GetTimeSeconds(), Start, End);
}

void UWeaponStateSting::OnAsyncTraceHitValidActor(const FHitResult& TraceHit, FVector& OutEndLocation,
                                                  const FRotator& ImpactRotation, const ERTSSurfaceType SurfaceTypeHit)
{
	Super::OnAsyncTraceHitValidActor(TraceHit, OutEndLocation, ImpactRotation, SurfaceTypeHit);
	if (bM_NetClient || M_PoisonDamagePerSecond <= 0.f || not IsValid(World))
	{
		return;
	}
	// Null when the stab already killed him.
	ASquadUnit* const Soldier = WeaponStateStingStatics::FindSoldier(TraceHit);
	UPDPoisonSubsystem* const Poison = World->GetSubsystem<UPDPoisonSubsystem>();
	if (IsValid(Soldier) && IsValid(Poison))
	{
		Poison->PoisonSoldier(*Soldier, M_PoisonDamagePerSecond, M_PoisonSeconds);
	}
}

AActor* UWeaponStateSting::GetStabTarget() const
{
	return IsValid(WeaponOwner.GetObject()) ? WeaponOwner->GetTargetActor(WeaponIndex) : nullptr;
}

FVector UWeaponStateSting::GetOwnerAimPoint() const
{
	return IsValid(WeaponOwner.GetObject()) ? WeaponOwner->GetTargetLocation(WeaponIndex) : FVector::ZeroVector;
}

FVector UWeaponStateSting::GetStabStart() const
{
	const AActor* const Owner = MeshComponent->GetOwner();
	// The sting of a squad unit is a child actor of the creature. A vehicle's drill already sits in its bow.
	const AActor* const Creature = IsValid(Owner) ? Owner->GetParentActor() : nullptr;
	return IsValid(Creature) ? Creature->GetActorLocation() : MeshComponent->GetComponentLocation();
}

FVector UWeaponStateSting::GetStabGoal(const FVector& Start) const
{
	if (bM_NetClient)
	{
		return ExplicitAimPoint;
	}
	const AActor* const Target = GetStabTarget();
	if (not IsValid(Target))
	{
		// Ordered to attack the ground.
		return GetOwnerAimPoint();
	}
	FVector Surface = Target->GetActorLocation();
	(void)PDReach::FindNearestSurface(*Target, Start, TraceChannel, Surface);
	return Surface;
}

bool UWeaponStateSting::TryMakeHitOnSoldier(const FVector& Start, const FVector& Goal, FHitResult& OutHit) const
{
	if (bM_NetClient)
	{
		return false;
	}
	ASquadUnit* const Soldier = Cast<ASquadUnit>(GetStabTarget());
	const float MostDistance = WeaponData.Range + WeaponStateStingStatics::SoldierMovedCm;
	if (not IsValid(Soldier) || FVector::Dist(Start, Goal) > MostDistance)
	{
		return false;
	}
	OutHit = FHitResult(Soldier, Soldier->GetCapsuleComponent(), Goal, (Start - Goal).GetSafeNormal());
	OutHit.TraceStart = Start;
	OutHit.TraceEnd = Goal;
	return true;
}
