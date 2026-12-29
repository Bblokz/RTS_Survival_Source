// Copyright (C) Bas Blokzijl - All rights reserved.

#include "AttackMoveSight.h"

#include "Components/SlateWrapperTypes.h"
#include "Engine/World.h"
#include "GameFramework/DamageType.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/RTSComponents/ShieldComponent/ShieldComponent.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/CollisionSetup/RTSPlayerCollision.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Weapons/HullWeaponComponent/HullWeaponComponent.h"
#include "RTS_Survival/Weapons/Turret/CPPTurretsMaster.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"

namespace AttackMoveSightPrivate
{
	// About where a soldier holds his weapon and where a tank carries its gun, above the ground.
	constexpr double GunHeightCm = 150.0;
	constexpr double HullMiddleCm = 100.0;
	constexpr double HullTopCm = 180.0;
	// The top of a soldier's capsule is air above his head.
	constexpr double HeadBelowTopCm = 15.0;

	TArray<const ASquadUnit*> GetSoldiers(const AActor& Unit)
	{
		TArray<const ASquadUnit*> Soldiers;
		const ASquadController* const Squad = Cast<ASquadController>(&Unit);
		if (not IsValid(Squad))
		{
			return Soldiers;
		}
		for (ASquadUnit* const Soldier : Squad->GetSquadUnitsForNetRoster())
		{
			if (RTSFunctionLibrary::RTSIsValid(Soldier))
			{
				Soldiers.Add(Soldier);
			}
		}
		return Soldiers;
	}

	TArray<UWeaponState*> GetWeapons(const AActor& Unit)
	{
		// The getters of the weapon owners are not const, but only hand out their lists.
		AActor* const Owner = const_cast<AActor*>(&Unit);
		if (ASquadController* const Squad = Cast<ASquadController>(Owner))
		{
			return Squad->GetWeaponsOfSquad();
		}
		TArray<UWeaponState*> Weapons;
		const ATankMaster* const Tank = Cast<ATankMaster>(Owner);
		if (not IsValid(Tank))
		{
			return Weapons;
		}
		for (ACPPTurretsMaster* const Turret : Tank->GetTurrets())
		{
			Weapons.Append(IsValid(Turret) ? Turret->GetWeapons() : TArray<UWeaponState*>());
		}
		for (UHullWeaponComponent* const Gun : Tank->GetHullWeapons())
		{
			Weapons.Append(IsValid(Gun) ? Gun->GetWeapons() : TArray<UWeaponState*>());
		}
		return Weapons;
	}

	/** Shells, bombs and rockets that come down from above, or steer around what stands in the way. */
	bool GetFiresOverObstacles(const UWeaponState& Weapon)
	{
		return Weapon.IsA<UWeaponStateArchProjectile>() || Weapon.IsA<UWeaponStateSplitterArchProjectile>()
			|| Weapon.IsA<UWeaponStateRocketProjectile>() || Weapon.IsA<UVerticalRocketWeaponState>();
	}

	/** @return Whether a shot from here gets to this place on the target; the same rule as the firing lanes of the cover finder. */
	bool GetIsShotClearTo(const AActor& Shooter, const FVector& Gun, const AActor& Target, const double HeightCm, const int32 Player)
	{
		FCollisionQueryParams Query(SCENE_QUERY_STAT(AttackMoveSight), true, &Shooter);
		FRTSPlayerCollision::ApplyWeaponIgnoreMask(Query, Player);
		FHitResult Hit;
		const bool bIsStopped = Shooter.GetWorld()->LineTraceSingleByChannel(
			Hit, Gun, Target.GetActorLocation() + FVector::UpVector * HeightCm, FRTSPlayerCollision::GetWeaponTraceChannel(Player), Query);
		if (not bIsStopped)
		{
			return true;
		}
		const AActor* const Struck = Hit.GetActor();
		const int32 StruckPlayer = FRTSPlayerCollision::GetOwningPlayerOfHit(Struck, Hit.GetComponent());
		// Map geometry has no owner, and AreHostile reads any odd owner as the first AI player.
		const bool bIsEnemy = StruckPlayer > 0 && FRTSPlayers::AreHostile(Player, StruckPlayer);
		return bIsEnemy || Struck == &Target || (IsValid(Struck) && Struck->IsAttachedTo(&Target));
	}

	/** Low cover hides the middle only: whoever looks over sandbags can still be fought. */
	bool GetIsShotClear(const AActor& Shooter, const FVector& Gun, const AActor& Target, const int32 Player)
	{
		// A soldier's origin is his middle, that of a vehicle lies on the ground.
		const bool bIsSoldier = Target.IsA<ASquadUnit>();
		const double MiddleCm = bIsSoldier ? 0.0 : HullMiddleCm;
		const double TopCm = bIsSoldier ? FMath::Max(0.0, Target.GetSimpleCollisionHalfHeight() - HeadBelowTopCm) : HullTopCm;
		return GetIsShotClearTo(Shooter, Gun, Target, MiddleCm, Player) || GetIsShotClearTo(Shooter, Gun, Target, TopCm, Player);
	}

	float GetHealthWithShield(const AActor& Target)
	{
		const UHealthComponent* const Health = Target.FindComponentByClass<UHealthComponent>();
		const UShieldComponent* const Shield = Target.FindComponentByClass<UShieldComponent>();
		return (IsValid(Health) ? Health->GetCurrentHealth() : 0.f) + (IsValid(Shield) ? Shield->GetCurrentShields() : 0.f);
	}

	/** Soldiers stand apart, so the nearest one counts. */
	double GetDistanceCm(const AActor& Unit, const AActor& Target)
	{
		const TArray<const ASquadUnit*> Soldiers = GetSoldiers(Unit);
		double Nearest = Soldiers.IsEmpty() ? FVector::Dist(Unit.GetActorLocation(), Target.GetActorLocation()) : MAX_dbl;
		for (const ASquadUnit* const Soldier : Soldiers)
		{
			Nearest = FMath::Min(Nearest, FVector::Dist(Soldier->GetActorLocation(), Target.GetActorLocation()));
		}
		return Nearest;
	}
}

bool UAttackMoveRule::GetIsOn(const UWorld* const World)
{
	const UAttackMoveRule* const Rule = IsValid(World) ? World->GetSubsystem<UAttackMoveRule>() : nullptr;
	return IsValid(Rule) && Rule->bM_IsOn;
}

FVector FAttackMoveSight::GetPlace(const AActor& Unit)
{
	const TArray<const ASquadUnit*> Soldiers = AttackMoveSightPrivate::GetSoldiers(Unit);
	return Soldiers.IsEmpty() ? Unit.GetActorLocation() : Soldiers[0]->GetActorLocation();
}

bool FAttackMoveSight::GetIsLineClear(const AActor& Unit, const AActor& Target)
{
	using namespace AttackMoveSightPrivate;
	const int32 Player = FRTSPlayers::GetOwningPlayerOfActor(&Unit);
	const TArray<const ASquadUnit*> Soldiers = GetSoldiers(Unit);
	if (Soldiers.IsEmpty())
	{
		return GetIsShotClear(Unit, Unit.GetActorLocation() + FVector::UpVector * GunHeightCm, Target, Player);
	}
	return Soldiers.ContainsByPredicate([&Target, Player](const ASquadUnit* const Soldier)
	{
		// A soldier's origin is his middle.
		const FVector Feet = Soldier->GetActorLocation() - FVector::UpVector * Soldier->GetSimpleCollisionHalfHeight();
		return GetIsShotClear(*Soldier, Feet + FVector::UpVector * GunHeightCm, Target, Player);
	});
}

FAttackMoveLook FAttackMoveSight::Look(const AActor& Unit, const AActor& Target, const bool bCanFight)
{
	using namespace AttackMoveSightPrivate;
	FAttackMoveLook Look;
	Look.TargetHealth = GetHealthWithShield(Target);
	Look.bCanFight = bCanFight;
	float Reach = 0.f;
	bool bFiresOverObstacles = false;
	for (const UWeaponState* const Weapon : GetWeapons(Unit))
	{
		if (not IsValid(Weapon))
		{
			continue;
		}
		const FWeaponData& Data = Weapon->GetRawWeaponData();
		Reach = FMath::Max(Reach, Weapon->GetWeaponRangeBehaviourAdjusted());
		Look.SlowestReloadSeconds = FMath::Max3(Look.SlowestReloadSeconds, Data.ReloadSpeed, Data.BaseCooldown);
		bFiresOverObstacles |= GetFiresOverObstacles(*Weapon);
	}
	Look.bIsInReach = GetDistanceCm(Unit, Target) <= Reach;
	Look.bIsLineBlocked = Look.bIsInReach && not bFiresOverObstacles && not GetIsLineClear(Unit, Target);
	return Look;
}
