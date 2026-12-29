// Copyright (C) Bas Blokzijl - All rights reserved.

#include "VelbertSalvos.h"

#include "RTS_Survival/Missions/Velbert/VelbertEngine.h"

#include "RTS_Survival/Game/GameState/CPPGameState.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/Barrage/BarrageProjectileMover.h"
#include "RTS_Survival/Missions/Velbert/Data/VelbertData.h"
#include "RTS_Survival/Missions/Velbert/Director/VelbertDirector.h"
#include "RTS_Survival/Missions/Velbert/Enemy/VelbertUnits.h"
#include "RTS_Survival/Missions/Velbert/Guns/VelbertGunsRules.h"
#include "RTS_Survival/Missions/Velbert/Guns/VelbertShellMarks.h"
#include "RTS_Survival/Missions/Velbert/Parts/VelbertDeathLink.h"
#include "RTS_Survival/Missions/Velbert/Parts/VelbertSitesPart.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Weapons/Projectile/Projectile.h"
#include "RTS_Survival/Weapons/Projectile/ProjectileVfxSettings/ProjectileVfxSettings.h"
#include "RTS_Survival/Weapons/SmallArmsProjectileManager/SmallArmsProjectileManager.h"
#include "RTS_Survival/Weapons/Turret/CPPTurretsMaster.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponShellType/WeaponShellType.h"

namespace VelbertSalvosPrivate
{
	// A shell that is still seen this long after it had to land missed the ground.
	constexpr float LateSeconds = 1.f;
	// Above the ground, for a gun without a muzzle.
	constexpr double MuzzleHeightCm = 250.0;

	bool GetIsFlying(const FVelbertShell& Shell)
	{
		const AProjectile* const Projectile = Shell.Projectile.Get();
		return IsValid(Projectile) && not Projectile->IsHidden() && Projectile->GetLaunchSerial() == Shell.Launch;
	}

	bool GetIsDown(const FVelbertShell& Shell, const float FlightSeconds)
	{
		if (Shell.Projectile.IsExplicitlyNull())
		{
			return Shell.FlownSeconds >= FlightSeconds;
		}
		return not GetIsFlying(Shell) || Shell.FlownSeconds >= FlightSeconds + LateSeconds;
	}

	UWeaponState* FindBiggestWeapon(AActor& Gun)
	{
		UWeaponState* Biggest = nullptr;
		for (const ACPPTurretsMaster* const Turret : VelbertUnits::GetTurrets(Gun))
		{
			UWeaponState* const Weapon = Turret->GetLargestCalibreWeapon();
			const bool bIsBigger = IsValid(Weapon) && (not Biggest
				|| Weapon->GetRawWeaponData().WeaponCalibre > Biggest->GetRawWeaponData().WeaponCalibre);
			Biggest = bIsBigger ? Weapon : Biggest;
		}
		return Biggest;
	}

	FVector FindMuzzle(const AActor& Gun, const UWeaponState* const Weapon)
	{
		const UMeshComponent* const Mesh = Weapon ? Weapon->GetWeaponMeshComponent() : nullptr;
		return IsValid(Mesh) ? Mesh->GetSocketLocation(Weapon->GetWeaponSocket())
			: Gun.GetActorLocation() + FVector::UpVector * MuzzleHeightCm;
	}

	/** @brief The guns stand side by side; a shell must not burst on its own battery. */
	TArray<AActor*> CollectBattery(const TArray<AActor*>& Guns)
	{
		TArray<AActor*> Battery = Guns;
		for (AActor* const Gun : Guns)
		{
			Battery.Append(VelbertUnits::GetTurrets(*Gun));
			if (ASquadController* const Crew = Cast<ASquadController>(Gun))
			{
				const TArray<ASquadUnit*> Soldiers = Crew->GetSquadUnitsChecked();
				Battery.Append(Soldiers);
			}
		}
		return Battery;
	}

	/** @return The tags of the mills or halls of this place that still stand; none for a basket. */
	TArray<FName> GetStandingTags(const FVelbertState& State, const EVelbertPlace Place)
	{
		TArray<FName> Tags;
		if (Place == EVelbertPlace::Workshop)
		{
			for (int32 Mill = 0; Mill < State.LostMills.Num(); ++Mill)
			{
				if (not State.LostMills[Mill])
				{
					Tags.Add(UVelbertSitesPart::MakeTag(TEXT("Mill"), Mill + 1));
				}
			}
			return Tags;
		}
		const int32 Lie = FVelbertState::GetLieOfPlace(Place);
		for (int32 Hall = 0; State.Lies.IsValidIndex(Lie) && Hall < State.Lies[Lie].Dummies.Num(); ++Hall)
		{
			if (State.Lies[Lie].Dummies[Hall] == EVelbertDummy::Standing)
			{
				Tags.Add(UVelbertSitesPart::MakeDummyTag(Lie, Hall));
			}
		}
		return Tags;
	}

	/** @return The nearest building that stands and that the guns reach; null when there is none. */
	const AActor* FindNearestStanding(const AVelbertDirector& Director, const EVelbertPlace Place, const FVector2D& From)
	{
		const AActor* Nearest = nullptr;
		double Best = TNumericLimits<double>::Max();
		for (const FName Tag : GetStandingTags(Director.GetState(), Place))
		{
			const AActor* const Building = Director.FindTagged(Tag);
			if (not IsValid(Building))
			{
				continue;
			}
			const FVector2D Spot(Building->GetActorLocation());
			const double Distance = FVector2D::Distance(Spot, From);
			if (Distance < Best && Director.GetRules().GetIsSpotInReach(Spot, Director.GetState().Guns.Place))
			{
				Best = Distance;
				Nearest = Building;
			}
		}
		return Nearest;
	}
}

void UVelbertSalvos::Begin(AVelbertDirector& Director)
{
	M_Director = &Director;
	M_RingMaterial = AVelbertShellMark::LoadMaterial(Director.GetTuning().World.ShellRingMaterial);
	FindPool();
}

void UVelbertSalvos::Clear()
{
	Aim(EVelbertPlace::None);
	for (const FVelbertSalvo& Salvo : M_Salvos)
	{
		for (const FVelbertShell& Shell : Salvo.InAir)
		{
			if (VelbertSalvosPrivate::GetIsFlying(Shell))
			{
				Shell.Projectile->SetProjectileDormant();
			}
		}
		if (Salvo.Ring.IsValid())
		{
			(void)Salvo.Ring->Destroy();
		}
	}
	M_Salvos.Reset();
}

void UVelbertSalvos::Aim(const EVelbertPlace Place)
{
	if (Place == M_AimPlace)
	{
		return;
	}
	if (M_AimRing.IsValid())
	{
		(void)M_AimRing->Destroy();
	}
	M_AimPlace = Place;
	if (Place == EVelbertPlace::None)
	{
		M_AimRing.Reset();
		return;
	}
	M_AimCentre = FindTarget(Place);
	M_AimRing = LayRing(M_AimCentre);
}

void UVelbertSalvos::Fire(const EVelbertPlace Place, const int32 Shells)
{
	if (Place == EVelbertPlace::None || Shells <= 0)
	{
		return;
	}
	if (M_Salvos.Num() >= GetNumbers().MostSalvos)
	{
		UE_LOG(LogVelbert, Display, TEXT("RTS_VELBERT salvo skipped: %d are still falling"), M_Salvos.Num());
		return;
	}
	// The ring of the aim becomes the ring of the salvo.
	Aim(Place);
	FVelbertSalvo& Salvo = M_Salvos.AddDefaulted_GetRef();
	Salvo.Centre = M_AimCentre;
	Salvo.Ring = M_AimRing;
	Salvo.Left = Shells;
	Salvo.ShellSeconds = GetNumbers().ShellSeconds;
	Salvo.ClockSeconds = GetAimClockSeconds();
	M_AimRing.Reset();
	M_AimPlace = EVelbertPlace::None;
}

void UVelbertSalvos::FireForFilm(const FVector& Centre, const int32 Shells, const float WithinSeconds)
{
	FVelbertSalvo& Salvo = M_Salvos.AddDefaulted_GetRef();
	Salvo.Centre = Centre;
	Salvo.Ring = LayRing(Centre);
	Salvo.Left = Shells;
	Salvo.ShellSeconds = WithinSeconds / FMath::Max(1, Shells - 1);
	Salvo.ClockSeconds = GetNumbers().ShellFlightSeconds;
	Salvo.bIsHarmless = true;
}

void UVelbertSalvos::Step(const float Seconds, const TArray<AActor*>& Guns)
{
	for (int32 Index = M_Salvos.Num() - 1; Index >= 0; --Index)
	{
		FVelbertSalvo& Salvo = M_Salvos[Index];
		StepShells(Salvo, Seconds);
		StepShots(Salvo, Seconds, Guns);
		if (Salvo.Left > 0 || not Salvo.InAir.IsEmpty())
		{
			continue;
		}
		if (Salvo.Ring.IsValid())
		{
			(void)Salvo.Ring->Destroy();
		}
		M_Salvos.RemoveAt(Index);
	}
	StepClocks();
}

float UVelbertSalvos::GetSecondsToLanding() const
{
	float Soonest = FVelbertState::NotYet;
	for (const FVelbertSalvo& Salvo : M_Salvos)
	{
		if (Salvo.bHasLanded)
		{
			continue;
		}
		const float Seconds = GetSecondsToLanding(Salvo);
		Soonest = Soonest < 0.f ? Seconds : FMath::Min(Soonest, Seconds);
	}
	return Soonest;
}

float UVelbertSalvos::GetSecondsToLanding(const FVelbertSalvo& Salvo) const
{
	if (Salvo.bHasLanded)
	{
		return 0.f;
	}
	const float Flown = Salvo.InAir.IsEmpty() ? 0.f : Salvo.InAir[0].FlownSeconds;
	return FMath::Max(0.f, GetNumbers().ShellFlightSeconds - Flown);
}

float UVelbertSalvos::GetAimClockSeconds() const
{
	const AVelbertDirector* const Director = M_Director.Get();
	const float AimSeconds = IsValid(Director) ? Director->GetRules().GetNumbers().Guns.AimSeconds : 0.f;
	return AimSeconds + GetNumbers().ShellFlightSeconds;
}

void UVelbertSalvos::StepClocks() const
{
	const AVelbertDirector* const Director = M_Director.Get();
	if (M_AimRing.IsValid() && IsValid(Director))
	{
		const float Left = Director->GetState().Guns.AimLeft + GetNumbers().ShellFlightSeconds;
		M_AimRing->SetClock(VelbertShellRing::GetLitShare(Left, GetAimClockSeconds()));
	}
	for (const FVelbertSalvo& Salvo : M_Salvos)
	{
		if (Salvo.Ring.IsValid())
		{
			Salvo.Ring->SetClock(VelbertShellRing::GetLitShare(GetSecondsToLanding(Salvo), Salvo.ClockSeconds));
		}
	}
}

FVector UVelbertSalvos::FindTarget(const EVelbertPlace Place) const
{
	const AVelbertDirector* const Director = M_Director.Get();
	const int32 Index = static_cast<int32>(Place);
	if (not IsValid(Director) || not Director->GetRules().GetNumbers().Places.IsValidIndex(Index))
	{
		UE_LOG(LogVelbert, Warning, TEXT("RTS_VELBERT salvo: the layout has no place %d"), Index);
		return FVector::ZeroVector;
	}
	const FVector Middle = Director->GetGround(Director->GetRules().GetNumbers().Places[Index]);
	const TArray<FVector2D>& GunPlaces = Director->GetRules().GetNumbers().Guns.Places;
	const int32 GunPlace = Director->GetState().Guns.Place;
	const FVector2D From = GunPlaces.IsValidIndex(GunPlace) ? GunPlaces[GunPlace] : FVector2D(Middle);
	const AActor* const Building = VelbertSalvosPrivate::FindNearestStanding(*Director, Place, From);
	const FVector Ground = IsValid(Building) ? Building->GetActorLocation() : Middle;
	return AVelbertShellMark::FindGround(*Director->GetWorld(), Ground);
}

const FVelbertFighterNumbers& UVelbertSalvos::GetNumbers() const
{
	static const FVelbertFighterNumbers Defaults;
	const AVelbertDirector* const Director = M_Director.Get();
	return IsValid(Director) ? Director->GetTuning().Fighters : Defaults;
}

AVelbertShellMark* UVelbertSalvos::LayRing(const FVector& Centre) const
{
	const AVelbertDirector* const Director = M_Director.Get();
	if (not IsValid(Director) || not IsValid(M_RingMaterial))
	{
		return nullptr;
	}
	const FVelbertFighterNumbers& Numbers = Director->GetTuning().Fighters;
	// Every shell and its blast stay inside.
	return AVelbertShellMark::Lay(*Director->GetWorld(), *M_RingMaterial, Centre, Numbers.BatterySpread + Numbers.BatteryBlast);
}

void UVelbertSalvos::StepShots(FVelbertSalvo& Salvo, const float Seconds, const TArray<AActor*>& Guns)
{
	if (Salvo.Left <= 0)
	{
		return;
	}
	if (Guns.IsEmpty() || not M_Director.IsValid())
	{
		Salvo.Left = 0;
		return;
	}
	Salvo.UntilShell -= Seconds;
	if (Salvo.UntilShell > 0.f)
	{
		return;
	}
	Salvo.UntilShell += Salvo.ShellSeconds;
	Launch(Salvo, Guns);
	++Salvo.Fired;
	--Salvo.Left;
}

void UVelbertSalvos::StepShells(FVelbertSalvo& Salvo, const float Seconds) const
{
	int32 Landed = 0;
	for (int32 Index = Salvo.InAir.Num() - 1; Index >= 0; --Index)
	{
		FVelbertShell& Shell = Salvo.InAir[Index];
		if (VelbertSalvosPrivate::GetIsDown(Shell, GetNumbers().ShellFlightSeconds))
		{
			++Landed;
			Salvo.InAir.RemoveAt(Index);
			continue;
		}
		Shell.FlownSeconds += Seconds;
	}
	if (Landed > 0 && not Salvo.bHasLanded && M_Director.IsValid())
	{
		Salvo.bHasLanded = true;
		if (Salvo.bIsHarmless)
		{
			return;
		}
		VelbertDeathLink::NoteSalvo(*M_Director->GetWorld(), Salvo.Centre);
	}
}

void UVelbertSalvos::Launch(FVelbertSalvo& Salvo, const TArray<AActor*>& Guns)
{
	using namespace VelbertSalvosPrivate;
	AActor* const Gun = Guns[VelbertGunsRules::GetGunOfShell(Salvo.Fired, Guns.Num())];
	const AVelbertDirector& Director = *M_Director;
	const UWorld& World = *Director.GetWorld();
	FVelbertShell& Shell = Salvo.InAir.AddDefaulted_GetRef();
	if (not M_Pool.IsValid())
	{
		FindPool();
	}
	AProjectile* const Projectile = M_Pool.IsValid() ? M_Pool->GetDormantTankProjectile() : nullptr;
	if (not IsValid(Projectile))
	{
		UE_LOG(LogVelbert, Warning, TEXT("RTS_VELBERT salvo: no shell left in the pool"));
		return;
	}
	const UWeaponState* const Weapon = FindBiggestWeapon(*Gun);
	const FVector2D Scatter = VelbertGunsRules::GetScatter(FMath::FRand(), FMath::FRand(), Director.GetTuning().Fighters.BatterySpread);
	const FVector Target = AVelbertShellMark::FindGround(World, Salvo.Centre + FVector(Scatter, 0.0));

	FBarrageShellFlight Flight;
	Flight.LaunchLocation = FindMuzzle(*Gun, Weapon);
	const FVelbertShellThrow Throw = VelbertGunsRules::SolveThrow(Flight.LaunchLocation, Target, GetNumbers().ShellFlightSeconds, GetNumbers().ShellApexCm);
	Flight.LaunchVelocity = Throw.Velocity;
	Flight.GravityScale = Throw.Gravity / FMath::Max(1.f, FMath::Abs(World.GetGravityZ()));
	Flight.FlightTimeSeconds = GetNumbers().ShellFlightSeconds;

	FWeaponData Data = MakeShellData(Weapon);
	if (Salvo.bIsHarmless)
	{
		Data.BaseDamage = 0.f;
		Data.DamageFlux = 0;
		Data.ShrapnelDamage = 0.f;
		Data.ShrapnelParticles = 0;
		Data.RadixiteDotTotalDamage = 0.f;
	}
	FProjectileVfxSettings Look;
	Look.ShellType = Data.ShellType;
	Look.WeaponCaliber = Data.WeaponCalibre;
	Look.ProjectileNiagaraSystem = EProjectileNiagaraSystem::TankShell;
	const FWeaponVFX* const Effects = Weapon ? Weapon->GetWeaponVfx() : nullptr;
	Projectile->SetupBarrageProjectileForNewLaunch(Data, Effects ? *Effects : FWeaponVFX(), Look, Flight,
	                                               UVelbertSitesPart::ShieldPlayer, CollectBattery(Guns));
	Shell.Projectile = Projectile;
	Shell.Launch = Projectile->GetLaunchSerial();
}

FWeaponData UVelbertSalvos::MakeShellData(const UWeaponState* const Weapon)
{
	ACPPGameState* const GameState = FRTS_Statics::GetGameState(M_Director.Get());
	const FWeaponData* const Howitzer = IsValid(GameState)
		? GameState->GetWeaponDataOfPlayer(UVelbertSitesPart::ShieldPlayer, EWeaponName::ML20_152MM_Pit) : nullptr;
	if (not Howitzer)
	{
		UE_LOG(LogVelbert, Warning, TEXT("RTS_VELBERT salvo: no data of the ML-20, the gun's own shell is used"));
		return IsValid(Weapon) ? Weapon->GetWeaponDataAdjustedForShellType() : FWeaponData();
	}
	FWeaponData Raw = *Howitzer;
	Raw.ShellType = EWeaponShellType::Shell_HE;
	// The table holds the shell before its type changes the damage; only a weapon can work that out.
	if (not M_Calculator)
	{
		M_Calculator = NewObject<UWeaponState>(this);
	}
	M_Calculator->OverwriteCachedWeaponData(Raw);
	return M_Calculator->GetWeaponDataAdjustedForShellType();
}

void UVelbertSalvos::FindPool()
{
	ACPPGameState* const GameState = FRTS_Statics::GetGameState(M_Director.Get());
	if (not IsValid(GameState))
	{
		return;
	}
	GameState->RegisterCallbackForSmallArmsProjectileMgr(
		[WeakThis = MakeWeakObjectPtr(this)](const TObjectPtr<ASmallArmsProjectileManager>& Pool)
		{
			if (WeakThis.IsValid())
			{
				WeakThis->M_Pool = Pool.Get();
			}
		}, this);
}
