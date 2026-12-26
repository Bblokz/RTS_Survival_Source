// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WarsawDeathFireRule.h"

#include "Components/SlateWrapperTypes.h"
#include "EngineUtils.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathTarget.h"
#include "RTS_Survival/Game/GameState/GameUnitManager/GameUnitManager.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Weapons/HullWeaponComponent/HullWeaponComponent.h"
#include "RTS_Survival/Weapons/InfantryWeapon/InfantryWeaponMaster.h"
#include "RTS_Survival/Weapons/Turret/CPPTurretsMaster.h"
#include "RTS_Survival/Weapons/Turret/StandaloneTurret/StandaloneTurret.h"

DEFINE_LOG_CATEGORY_STATIC(LogWarsawDeathFire, Log, All);

namespace WarsawDeathFireRule
{
	// Weapon, mount, unit: more steps than any unit has.
	constexpr int32 MaxHolderSteps = 4;
}

bool FWarsawDeathFireRule::Update(UWorld& World, const float QuietRangeCm)
{
	for (auto Known = M_LeftAlone.CreateIterator(); Known; ++Known)
	{
		if (not Known->IsValid())
		{
			Known.RemoveCurrent();
		}
	}
	UGameUnitManager* const Units = FRTS_Statics::GetGameUnitManager(&World);
	if (not IsValid(Units))
	{
		return false;
	}
	const TArray<FVector> Enemies = GatherEnemiesOfPlayer(*Units);
	bool bHasTarget = false;
	for (TActorIterator<APurpleDeathTarget> Target(&World); Target; ++Target)
	{
		if (not RTSFunctionLibrary::RTSIsValid(*Target))
		{
			continue;
		}
		bHasTarget = true;
		const FVector Location = Target->GetActorLocation();
		const bool bIsEnemyNear = Enemies.ContainsByPredicate([&Location, QuietRangeCm](const FVector& Enemy)
		{
			return FVector::DistSquared2D(Enemy, Location) < FMath::Square(QuietRangeCm);
		});
		SetLeftAlone(*Units, **Target, bIsEnemyNear);
	}
	if (not M_LeftAlone.IsEmpty())
	{
		ReleaseWeapons(World);
	}
	return bHasTarget;
}

bool FWarsawDeathFireRule::GetIsLeftAlone(const APurpleDeathTarget& Target) const
{
	return M_LeftAlone.Contains(&Target);
}

TArray<FVector> FWarsawDeathFireRule::GatherEnemiesOfPlayer(const UGameUnitManager& Units)
{
	uint8 EnemyMask = 0;
	for (int32 Player = RTSPlayers::HumanPlayer; Player <= RTSPlayers::MaxPlayers; ++Player)
	{
		EnemyMask |= FRTSPlayers::IsHostileToHuman(Player) ? FRTSPlayers::GetPlayerBit(Player) : 0;
	}
	// The growth itself is in neither list.
	TArray<FVector> Places;
	for (ATankMaster* const Tank : Units.GetTanksOfPlayers(EnemyMask))
	{
		if (RTSFunctionLibrary::RTSIsValid(Tank))
		{
			Places.Add(Tank->GetActorLocation());
		}
	}
	for (ASquadUnit* const Soldier : Units.GetSquadUnitsOfPlayers(EnemyMask))
	{
		if (RTSFunctionLibrary::RTSIsValid(Soldier))
		{
			Places.Add(Soldier->GetActorLocation());
		}
	}
	return Places;
}

void FWarsawDeathFireRule::SetLeftAlone(UGameUnitManager& Units, APurpleDeathTarget& Target, const bool bLeftAlone)
{
	if (GetIsLeftAlone(Target) == bLeftAlone)
	{
		return;
	}
	const uint8 Owner = static_cast<uint8>(FRTSPlayers::GetOwningPlayerOfActor(&Target));
	if (bLeftAlone)
	{
		Units.RemoveActorForPlayer(&Target, Owner);
		M_LeftAlone.Add(&Target);
	}
	else
	{
		Units.AddActorForPlayer(&Target, Owner);
		M_LeftAlone.Remove(&Target);
	}
	UE_LOG(LogWarsawDeathFire, Display, TEXT("WARSAW DEATH: %s is %s"), *Target.GetName(),
	       bLeftAlone ? TEXT("left alone, enemies are near") : TEXT("a target again"));
}

void FWarsawDeathFireRule::ReleaseWeapons(UWorld& World) const
{
	for (TActorIterator<ACPPTurretsMaster> Turret(&World); Turret; ++Turret)
	{
		if (GetHasToLetGo(Turret->GetCurrentTargetActor(), **Turret))
		{
			// Only this resets the target of a turret; it searches again at once.
			Turret->DisableTurret();
			Turret->SetAutoEngageTargets(false);
		}
	}
	for (TActorIterator<AInfantryWeaponMaster> Weapon(&World); Weapon; ++Weapon)
	{
		if (GetHasToLetGo(Weapon->GetCurrentTargetActor(), **Weapon))
		{
			Weapon->SetAutoEngageTargets(false);
		}
	}
	for (TActorIterator<AStandaloneTurret> Gun(&World); Gun; ++Gun)
	{
		if (GetHasToLetGo(Gun->GetCurrentTargetActor(), **Gun))
		{
			Gun->SetAutoEngageTargets(false);
		}
	}
	for (TActorIterator<ATankMaster> Tank(&World); Tank; ++Tank)
	{
		for (UHullWeaponComponent* const HullWeapon : Tank->GetHullWeapons())
		{
			if (IsValid(HullWeapon) && GetHasToLetGo(HullWeapon->GetCurrentTargetActor(), **Tank))
			{
				HullWeapon->SetAutoEngageTargets(false);
			}
		}
	}
}

bool FWarsawDeathFireRule::GetHasToLetGo(AActor* Target, AActor& Holder) const
{
	const APurpleDeathTarget* const Growth = Cast<APurpleDeathTarget>(Target);
	if (not IsValid(Growth) || not GetIsLeftAlone(*Growth))
	{
		return false;
	}
	ICommands* const Commands = FindCommandsOf(Holder);
	return Commands == nullptr || Commands->GetActiveCommandTargetActor() != Target;
}

ICommands* FWarsawDeathFireRule::FindCommandsOf(AActor& Holder)
{
	AActor* Unit = &Holder;
	for (int32 Step = 0; Step < WarsawDeathFireRule::MaxHolderSteps && IsValid(Unit); ++Step)
	{
		if (const ASquadUnit* const Soldier = Cast<ASquadUnit>(Unit))
		{
			return Soldier->GetHasSquadController() ? Soldier->GetSquadControllerChecked().Get() : nullptr;
		}
		if (ICommands* const Commands = Cast<ICommands>(Unit))
		{
			return Commands;
		}
		AActor* const Mount = IsValid(Unit->GetParentActor()) ? Unit->GetParentActor() : Unit->GetAttachParentActor();
		Unit = IsValid(Mount) ? Mount : Unit->GetOwner();
	}
	return nullptr;
}
