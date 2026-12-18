// Copyright (c) Bas Blokzijl. All rights reserved.
#include "RTS_Survival/Weapons/BulletStream/WeaponStateBulletStream.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"

#include "RTS_Survival/Weapons/BulletStream/BulletStreamComponent.h"
#include "RTS_Survival/RTSComponents/ShieldComponent/ShieldComponent.h"
#include "RTS_Survival/Weapons/WeaponData/FRTSWeaponHelpers/FRTSWeaponHelpers.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponOwner/WeaponOwner.h"

void UWeaponStateBulletStream::InitStream(const FInitWeaponStateDirectHit& Parameters, const int32 Index, UWorld& InWorld)
{
	WeaponHitType = EWeaponSystemType::BulletStream;
	FWeaponVFX Effects = Parameters.WeaponVFX;
	Effects.LaunchSound = nullptr;
	Effects.LaunchEffectSettings.LaunchEffect = nullptr;
	InitWeaponState(Parameters.OwningPlayer, Index, Parameters.GetWeaponNameEnum(), Parameters.WeaponBurstMode,
	                Parameters.WeaponOwner, Parameters.MeshComponent, Parameters.FireSocketName, &InWorld,
	                Effects, Parameters.WeaponShellCase, Parameters.BurstCooldown,
	                Parameters.SingleBurstAmountMaxBurstAmount, Parameters.MinBurstAmount,
	                Parameters.CreateShellCasingOnEveryRandomBurst, true);
	if (InWorld.GetNetMode() == NM_DedicatedServer)
	{
		return;
	}

	UBulletStreamComponent* Emitter = NewObject<UBulletStreamComponent>(MeshComponent->GetOwner());
	Emitter->SetupAttachment(MeshComponent, FireSocketName);
	Emitter->Configure(Effects, Parameters.BurstCooldown);
	Emitter->RegisterComponent();
	M_Emitter = Emitter;
}

void UWeaponStateBulletStream::CreateLaunchVfx(const FVector& LaunchLocation, const FVector& ForwardVector,
                                               const bool bCreateShellCase)
{
	// A single burst calls this just once. Emit the repeated flashes from FireWeaponSystem instead.
	if (bCreateShellCase && not GetIsWeaponHiddenInGame())
	{
		WeaponShellCase.SpawnShellCase();
	}
}

bool UWeaponStateBulletStream::GetIsValidEmitter() const
{
	if (M_Emitter.IsValid())
	{
		return true;
	}
	ReportErrorForWeapon(TEXT("Missing bullet stream emitter"));
	return false;
}

void UWeaponStateBulletStream::OnStopFire()
{
	if (UBulletStreamComponent* Emitter = M_Emitter.Get())
	{
		Emitter->StopLoop();
	}
}

void UWeaponStateBulletStream::FireWeaponSystem()
{
	if (not bM_ReplayingRound && FRTSNetRole::BlockClientFire(World))
	{
		return;
	}
	if (not World || not MeshComponent || not IsValid(WeaponOwner.GetObject()))
	{
		OnStopFire();
		return;
	}

	const FVector Start = GetLaunchAndForwardVector().Key;
	if (bM_NetClient)
	{
		if (not GetIsWeaponHiddenInGame() && GetIsValidEmitter())
		{
			M_Emitter->Emit(Start, ExplicitAimPoint, false);
		}
		return;
	}
	const FVector Direction = WeaponOwner->GetFireDirection(WeaponIndex);
	const float Reach = WeaponData.Range * DeveloperSettings::GameBalance::Ranges::TraceSimulationRangeMlt
		* GetFlightRangeMltForCurrentTarget();
	FVector End = FRTSWeaponHelpers::GetTraceEndWithAccuracy(Start, Direction, Reach, WeaponData.Accuracy,
	                                                        bIsAircraftWeapon);
	// At a shallow angle, vertical spread sends consecutive pulses hundreds of units apart on flat ground.
	// Keep the same random offset magnitude, but put it on the ground plane for explicit ground orders.
	if (not GetCurrentTargetActor())
	{
		const FVector Aim = WeaponOwner->GetTargetLocation(WeaponIndex);
		const FVector AimDirection = (Aim - Start).GetSafeNormal();
		if (not AimDirection.IsNearlyZero() && Reach > UE_SMALL_NUMBER)
		{
			const FVector Dispersion = End - Start - Direction.GetSafeNormal() * Reach;
			const FVector GroundSpread = FQuat::FindBetweenNormals(Direction.GetSafeNormal(), FVector::UpVector)
				.RotateVector(Dispersion);
			End = Start + (AimDirection * Reach + GroundSpread).GetSafeNormal() * Reach;
		}
	}
	FHitResult Hit;
	const bool bApplyDamage = ResolveContact(Start, End, Hit);
	if (World->GetNetMode() != NM_DedicatedServer && not GetIsWeaponHiddenInGame() && GetIsValidEmitter())
	{
		M_Emitter->Emit(Start, Hit.bBlockingHit ? Hit.ImpactPoint : End, Hit.bBlockingHit);
	}
	// Kills can synchronously stop or retarget the turret. Never restart its loop after that callback.
	if (bApplyDamage)
	{
		ApplyContact(Hit);
	}
}

bool UWeaponStateBulletStream::ResolveContact(const FVector& Start, const FVector& End, FHitResult& Hit) const
{
	FCollisionQueryParams Query(SCENE_QUERY_STAT(BulletStream), false);
	AppendIgnoredActorsToQuery(Query);
	constexpr float StreamRadius = 1.f;
	constexpr int32 MaxShieldLayers = 8;
	for (int32 Layer = 0; Layer < MaxShieldLayers; ++Layer)
	{
		if (not World->SweepSingleByChannel(Hit, Start, End, FQuat::Identity, TraceChannel,
		                                    FCollisionShape::MakeSphere(StreamRadius), Query))
		{
			return false;
		}
		const EShieldDamageResult Result = HandleTraceShieldHit(Hit, Start);
		if (Result != EShieldDamageResult::PassThrough || not Hit.GetComponent())
		{
			return Result == EShieldDamageResult::NotHandled && IsValid(Hit.GetActor());
		}
		Query.AddIgnoredComponent(Hit.GetComponent());
	}
	return false;
}

void UWeaponStateBulletStream::ApplyContact(const FHitResult& Hit)
{
	AActor* Receiver = nullptr;
	if (DidTracePen(Hit, Receiver) && IsValid(Receiver) && FluxDamageHitActor_DidActorDie(Receiver, WeaponData.BaseDamage))
	{
		OnActorKilled(Receiver);
	}
}
