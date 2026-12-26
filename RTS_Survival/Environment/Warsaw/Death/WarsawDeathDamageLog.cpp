// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CoreMinimal.h"
#include "Components/SlateWrapperTypes.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/Actor.h"
#include "GameFramework/DamageType.h"
#include "RTS_Survival/Utils/RTSMapTests/DamageHooks/DamageMapTestHooks.h"

#if RTS_WITH_MAP_TESTS

#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathTarget.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponNameConversion.h"
#include "UObject/UObjectIterator.h"

DEFINE_LOG_CATEGORY_STATIC(LogWarsawDeathDamage, Log, All);

namespace WarsawDeathDamageLog
{
	// The report names the actor that fired, not the weapon. A turret can carry a flamethrower and a machine gun, so the
	// weapon of that actor whose damage per hit is closest to the damage applied is named.
	const UWeaponState* FindWeapon(const AActor* const Attacker, const float Damage)
	{
		const UWeaponState* Closest = nullptr;
		float SmallestGap = TNumericLimits<float>::Max();
		for (TObjectIterator<UWeaponState> Weapon; Weapon; ++Weapon)
		{
			if (Attacker == nullptr || FDamageMapTestHooks::GetFiringActorOfWeaponState(*Weapon) != Attacker)
			{
				continue;
			}
			const float Gap = FMath::Abs(Weapon->GetRawWeaponData().BaseDamage - Damage);
			if (Gap < SmallestGap)
			{
				SmallestGap = Gap;
				Closest = *Weapon;
			}
		}
		return Closest;
	}

	void LogDamage(const FMapTestDamageReport& Report)
	{
		const AActor* const Victim = Report.Victim.Get();
		if (not IsValid(Victim) || not Victim->IsA<APurpleDeathTarget>())
		{
			return;
		}
		const AActor* const Attacker = Report.AttackingActor.Get();
		const UWeaponState* const Weapon = FindWeapon(Attacker, Report.AppliedDamage);
		const AActor* const Unit = Attacker && Attacker->GetAttachParentActor() ? Attacker->GetAttachParentActor() : Attacker;
		UE_LOG(LogWarsawDeathDamage, Display, TEXT("WAR_HURT %.2f %s player=%d by=%s of=%s weapon=%s type=%s damage=%.1f metres=%.1f killed=%d"),
		       Victim->GetWorld()->GetTimeSeconds(), *Victim->GetName(), Report.AttackingPlayer, *GetNameSafe(Attacker),
		       *GetNameSafe(Unit),
		       Weapon ? *Global_GetWeaponNameAsFName(Weapon->GetRawWeaponData().WeaponName).ToString() : TEXT("unknown"),
		       Weapon ? *UEnum::GetValueAsString(Weapon->GetRawWeaponData().DamageType) : TEXT("unknown"), Report.AppliedDamage,
		       Attacker ? FVector::Dist2D(Attacker->GetActorLocation(), Victim->GetActorLocation()) / 100.f : 0.f,
		       Report.bKilled ? 1 : 0);
	}

	FAutoConsoleCommand Hurt(
		TEXT("WAR.Death.Hurt"), TEXT("Logs every loss of health of the growth from now on: who, which weapon, which damage."),
		FConsoleCommandDelegate::CreateLambda([]()
		{
			static FDelegateHandle Handle;
			FDamageMapTestHooks::OnDamageApplied().Remove(Handle);
			Handle = FDamageMapTestHooks::OnDamageApplied().AddStatic(&LogDamage);
		}));

	FAutoConsoleCommandWithWorldAndArgs Soldiers(
		TEXT("WAR.Death.Soldiers"), TEXT("<x> <y> <radius>: logs the health of every soldier of player 1 there."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (Args.Num() < 3 || not IsValid(World))
			{
				return;
			}
			const FVector Centre(FCString::Atof(*Args[0]), FCString::Atof(*Args[1]), 0.f);
			for (TActorIterator<ASquadUnit> Soldier(World); Soldier; ++Soldier)
			{
				const UHealthComponent* const Health = Soldier->GetHealthComponent();
				const float Distance = FVector::Dist2D(Soldier->GetActorLocation(), Centre);
				if (not IsValid(Health) || Distance > FCString::Atof(*Args[2]) ||
					FRTSPlayers::GetOwningPlayerOfActor(*Soldier) != RTSPlayers::HumanPlayer)
				{
					continue;
				}
				UE_LOG(LogWarsawDeathDamage, Display, TEXT("WAR_MAN %.1f %s health %.0f of %.0f metres %.1f"),
				       World->GetTimeSeconds(), *Soldier->GetName(), Health->GetCurrentHealth(), Health->GetMaxHealth(),
				       Distance / 100.f);
			}
		}));
}

#endif
