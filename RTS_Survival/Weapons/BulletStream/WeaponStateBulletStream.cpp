// Copyright (c) Bas Blokzijl. All rights reserved.
#include "RTS_Survival/Weapons/BulletStream/WeaponStateBulletStream.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Game/Net/Events/RTSNetCues.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

#include "RTS_Survival/Weapons/BulletStream/BulletStreamComponent.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/RTSComponents/ShieldComponent/ShieldComponent.h"
#include "RTS_Survival/Weapons/WeaponData/FRTSWeaponHelpers/FRTSWeaponHelpers.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponOwner/WeaponOwner.h"
#include "RTS_Survival/Weapons/WeaponData/MultiProjectileWeapon/UWeaponStateMultiProjectile.h"

EWeaponName UWeaponStateBulletStream::ResolveVehicleWeapon(FInitWeaponStateDirectHit& Parameters, const UObject* Vehicle)
{
	const EWeaponName Weapon = Parameters.GetWeaponNameEnum();
	if (Weapon != EWeaponName::Ger_TankMG_7_6MM && Weapon != EWeaponName::Ger_TankMG_34B
		&& Weapon != EWeaponName::Ger_TankMG_13)
	{
		return Weapon;
	}
	// Child turrets run Blueprint BeginPlay before the hull sets its RTS subtype. Match the vehicle
	// Blueprint ancestry so inherited variants get the same gun without changing other users of this turret.
	const ATankMaster* Tank = Cast<ATankMaster>(Vehicle);
	if (not IsValid(Tank))
	{
		return Weapon;
	}
	static const TSet<FName> HalftrackClasses = {
		TEXT("Ger_ArmoredCar_Kettenkrad_C"),
		TEXT("Ger_ArmoredCar_Sdkfz250_C"),
		TEXT("Ger_ArmoredCar_Sdkfz250_37_C"),
		TEXT("Ger_ArmoredCar_251_Transport_C"),
		TEXT("Ger_ArmoredCar_251_MortarTW_C"),
		TEXT("Ger_ArmoredCar_Sdkfz-251_75mm_C"),
		TEXT("Ger_Vehicle_Sdkfz7Flak_C"),
		TEXT("Ger_Vehicle_Sdkfz_9_37_C"),
		TEXT("Ger_Vehicle_Panzerwerfer_C")
	};
	for (const UClass* Type = Tank->GetClass(); Type; Type = Type->GetSuperClass())
	{
		if (HalftrackClasses.Contains(Type->GetFName()))
		{
			Parameters.WeaponName = Global_GetWeaponNameAsFName(EWeaponName::Ger_TankMG_42);
			return EWeaponName::Ger_TankMG_42;
		}
	}
	return Weapon;
}

bool UWeaponStateBulletStream::TryResolveCommanderHullMG42(FInitWeaponStateDirectHit& Parameters, const UObject* Vehicle)
{
	const EWeaponName Weapon = Parameters.GetWeaponNameEnum();
	if (Weapon != EWeaponName::Ger_TankMG_7_6MM && Weapon != EWeaponName::Ger_TankMG_34B)
	{
		return false;
	}
	const ATankMaster* Tank = Cast<ATankMaster>(Vehicle);
	if (not IsValid(Tank))
	{
		return false;
	}
	// Class ancestry, as in ResolveVehicleWeapon: the hull initialises before the RTS subtype is set.
	static const TSet<FName> CommandTankClasses = {
		TEXT("Ger_Vehicle_PanzerIII_J_Commander_C"),
		TEXT("Ger_Vehicle_PanzerIV_Commander_C")
	};
	for (const UClass* Type = Tank->GetClass(); Type; Type = Type->GetSuperClass())
	{
		if (CommandTankClasses.Contains(Type->GetFName()))
		{
			Parameters.WeaponName = Global_GetWeaponNameAsFName(EWeaponName::Ger_TankMG_42);
			return true;
		}
	}
	return false;
}

void UWeaponStateBulletStream::ApplyVehicleMG42Setup(FInitWeaponStateDirectHit& Parameters)
{
	constexpr int32 HQBurstRounds = 42;
	constexpr float HQRoundInterval = .048f;
	Parameters.WeaponBurstMode = EWeaponFireMode::SingleBurst;
	Parameters.SingleBurstAmountMaxBurstAmount = HQBurstRounds;
	Parameters.BurstCooldown = HQRoundInterval;
}

void UWeaponStateBulletStream::InitFlakvierling(FInitWeaponStateMultiProjectile& Parameters, const int32 Index,
                                                UWorld& InWorld)
{
	for (const FName Socket : Parameters.FireSocketNames)
	{
		if (not Socket.IsNone() && Parameters.MeshComponent->DoesSocketExist(Socket))
		{
			M_Barrels.AddUnique(Socket);
		}
	}
	if (M_Barrels.IsEmpty())
	{
		RTSFunctionLibrary::ReportError("Flakvierling missing barrel sockets on " + Parameters.MeshComponent->GetName());
		M_Barrels.Add(Parameters.FireSocketName);
	}
	// The existing Blueprint pins count volleys. Stagger the four shells over one volley interval.
	constexpr int32 ShellsPerVolley = 4;
	constexpr int32 BurstLengthMultiplier = 3;
	Parameters.FireSocketName = M_Barrels[0];
	Parameters.WeaponBurstMode = EWeaponFireMode::RandomBurst;
	Parameters.MinBurstAmount *= ShellsPerVolley * BurstLengthMultiplier;
	Parameters.SingleBurstAmountMaxBurstAmount *= ShellsPerVolley * BurstLengthMultiplier;
	Parameters.BurstCooldown /= ShellsPerVolley;
	InitStream(Parameters, Index, InWorld);
}

bool UWeaponStateBulletStream::GetShouldPlayWeaponAnimationBeforeFire() const
{
	// The recoil montages already kick all four guns together.
	return M_NextBarrel == 0;
}

void UWeaponStateBulletStream::InitStream(const FInitWeaponStateDirectHit& Parameters, const int32 Index, UWorld& InWorld,
                                          const bool bCommanderOverload)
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
	EBulletStreamStyle Style = EBulletStreamStyle::MachineGun;
	if (not M_Barrels.IsEmpty())
	{
		Style = EBulletStreamStyle::Flakvierling;
	}
	else if (Parameters.GetWeaponNameEnum() == EWeaponName::DShk_12_7MM)
	{
		Style = EBulletStreamStyle::DShK;
	}
	else if (bCommanderOverload)
	{
		Style = EBulletStreamStyle::CommanderOverload;
	}
	Emitter->Configure(Effects, Parameters.BurstCooldown, Style);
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

	if (not M_Barrels.IsEmpty())
	{
		FireSocketName = M_Barrels[M_NextBarrel];
		M_NextBarrel = (M_NextBarrel + 1) % M_Barrels.Num();
	}
	const FVector Start = GetLaunchAndForwardVector().Key;
	const FVector End = RollStreamEnd(Start);
	FHitResult Hit;
	const bool bApplyDamage = ResolveContact(Start, End, Hit);
	if (World->GetNetMode() != NM_DedicatedServer && not GetIsWeaponHiddenInGame() && GetIsValidEmitter())
	{
		M_Emitter->Emit(Start, Hit.bBlockingHit ? Hit.ImpactPoint : End, Hit.bBlockingHit);
		FRTSNetCues::ProofSome(MeshComponent->GetOwner(), Hit.bBlockingHit ? TEXT("stream_hit") : TEXT("stream_miss"));
	}
	// Kills can synchronously stop or retarget the turret. Never restart its loop after that callback.
	if (bApplyDamage)
	{
		ApplyContact(Hit);
	}
}

FVector UWeaponStateBulletStream::RollStreamEnd(const FVector& Start)
{
	const FVector Direction = bM_NetClient ? (ExplicitAimPoint - Start).GetSafeNormal()
		: WeaponOwner->GetFireDirection(WeaponIndex);
	const float Reach = WeaponData.Range * DeveloperSettings::GameBalance::Ranges::TraceSimulationRangeMlt
		* GetFlightRangeMltForCurrentTarget();
	FVector End = FRTSWeaponHelpers::GetTraceEndWithAccuracy(Start, Direction, Reach, WeaponData.Accuracy,
	                                                        bIsAircraftWeapon);
	// At a shallow angle, vertical spread sends consecutive pulses hundreds of units apart on flat ground.
	// Keep the same random offset magnitude, but put it on the ground plane for explicit ground orders.
	const bool bGroundOrder = bM_NetClient ? not NetCopy_HasLoopActor() : not GetCurrentTargetActor();
	if (bGroundOrder)
	{
		const FVector Aim = bM_NetClient ? ExplicitAimPoint : WeaponOwner->GetTargetLocation(WeaponIndex);
		const FVector AimDirection = (Aim - Start).GetSafeNormal();
		if (not AimDirection.IsNearlyZero() && Reach > UE_SMALL_NUMBER)
		{
			const FVector Dispersion = End - Start - Direction.GetSafeNormal() * Reach;
			const FVector GroundSpread = FQuat::FindBetweenNormals(Direction.GetSafeNormal(), FVector::UpVector)
				.RotateVector(Dispersion);
			End = Start + (AimDirection * Reach + GroundSpread).GetSafeNormal() * Reach;
		}
	}
	return End;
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
		if (bM_NetClient)
		{
			// Only the spark: shields and units lose their strength on the host.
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
