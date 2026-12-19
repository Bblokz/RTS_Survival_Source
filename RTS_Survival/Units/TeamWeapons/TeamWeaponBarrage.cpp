// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Units/TeamWeapons/TeamWeaponBarrage.h"
#include "RTS_Survival/Game/Net/Smoke/RTSNetSmokeEventLines.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"

#include "RTS_Survival/Units/TeamWeapons/TeamWeapon.h"
#include "RTS_Survival/Units/TeamWeapons/TeamWeaponController.h"
#include "RTS_Survival/Behaviours/Derived/BehaviourWeapon/BehWeaponOverwriteVFX.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"
#include "UObject/ConstructorHelpers.h"

UTeamWeaponBarrage::UTeamWeaponBarrage()
{
	// Match the Brummbar card while using the existing mortar and artillery icons.
	static ConstructorHelpers::FClassFinder<UBehWeaponOverwriteVFX> Effect(
		TEXT("/Game/RTS_Survival/Blueprints/Behaviours/ForAimAbility/Beh_Aim_BrumbarBarrage"));
	M_AimAbilitySettings.BehaviourApplied = Effect.Class;
	M_AimAbilitySettings.AimAssistType = EPlayerAimAbilityTypes::LargeCrosshair;
	M_AimAbilitySettings.PreferredAbilityIndex = 11;
	M_AimAbilitySettings.Cooldown = 120;
	M_AimAbilitySettings.BehaviourDuration = 15.f;
	M_AimAbilitySettings.Radius = 1500.f;
	M_AimAbilitySettings.AbilitiesToRemove = { EAbilityID::IdMove };
}

TOptional<EAimAbilityType> UTeamWeaponBarrage::GetBarrageType(const ESquadSubtype Subtype)
{
	switch (Subtype)
	{
	case ESquadSubtype::Squad_Ger_GrW42_80mm:
	case ESquadSubtype::Squad_Rus_80mm_Mortar:
	case ESquadSubtype::Squad_Rus_120mm_Mortar:
		return EAimAbilityType::MortarBarrage;
	case ESquadSubtype::Squad_Ger_LefH18:
	case ESquadSubtype::Squad_Ger_SFH18_150mm:
	case ESquadSubtype::Squad_Ger_210MM_Morser:
	case ESquadSubtype::Squad_Rus_M1938_122mm:
	case ESquadSubtype::Squad_Rus_B4_203mm:
	case ESquadSubtype::Squad_Rus_ML20_152mm:
		return EAimAbilityType::HeArtilleryBarrage;
	case ESquadSubtype::Squad_Ger_Nebelwerfer:
		return EAimAbilityType::SmallRocketBarrage;
	default:
		return {};
	}
}

void UTeamWeaponBarrage::InitBarrage(const EAimAbilityType Type)
{
	M_AimAbilitySettings.AimAbilityType = Type;
	RegisterComponent();
}

void UTeamWeaponBarrage::PrepareBarrage()
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	SwapAbilityToCancel();
}

void UTeamWeaponBarrage::StartDeployedBarrage(const FVector& TargetLocation)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	// The controller already completed the move and deployment, so skip the generic squad move.
	HandleAbilityInRange(TargetLocation);
}

ATeamWeapon* UTeamWeaponBarrage::GetMountedUnit() const
{
	const ATeamWeaponController* const Crew = Cast<ATeamWeaponController>(GetOwner());
	return IsValid(Crew) ? Crew->GetControlledTeamWeaponNoReport() : nullptr;
}

bool UTeamWeaponBarrage::CollectWeaponStates(TArray<UWeaponState*>& OutWeaponStates, float& OutMaxRange) const
{
	OutWeaponStates.Reset();
	OutMaxRange = 0.f;
	ATeamWeapon* const MountedUnit = GetMountedUnit();
	if (not IsValid(MountedUnit))
	{
		return false;
	}
	for (UWeaponState* const State : MountedUnit->GetWeapons())
	{
		if (IsValid(State))
		{
			OutWeaponStates.Add(State);
			OutMaxRange = FMath::Max(OutMaxRange, State->GetRange());
		}
	}
	return OutMaxRange > 0.f;
}

void UTeamWeaponBarrage::SetWeaponsDisabled()
{
	if (ATeamWeapon* const MountedUnit = GetMountedUnit())
	{
		MountedUnit->DisableTurret();
	}
}

void UTeamWeaponBarrage::SetWeaponsAutoEngage(const bool bUseLastTarget)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	if (ATeamWeapon* const MountedUnit = GetMountedUnit())
	{
		MountedUnit->SetAutoEngageTargets(bUseLastTarget);
	}
}

void UTeamWeaponBarrage::FireWeaponsAtLocation(const FVector& TargetLocation)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	if (ATeamWeapon* const MountedUnit = GetMountedUnit())
	{
		MountedUnit->SetEngageGroundLocation(TargetLocation);
	}
}
