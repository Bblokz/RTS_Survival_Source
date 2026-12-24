// Copyright (C) Bas Blokzijl - All rights reserved.

#include "HEShellKnockdown.h"

#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "HEShellKnockdownSettings.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/Behaviours/Derived/Suppression/InfantryKnockdown.h"
#include "RTS_Survival/Buildings/FieldTrench/ShellProtection/TrenchBlastShield.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponShellType/WeaponShellType.h"

DEFINE_LOG_CATEGORY(LogRTSHEShellKnockdown);

float FHEShellKnockdown::GetRadius(const EWeaponShellType ShellType, const int32 CalibreMm)
{
	const UHEShellKnockdownSettings* Settings = UHEShellKnockdownSettings::Get();
	if (not Settings->bEnabled || ShellType != EWeaponShellType::Shell_HE)
	{
		return 0.f;
	}
	return Settings->GetRadiusForCalibre(CalibreMm);
}

FHEShellKnockdownResult FHEShellKnockdown::KnockDown(UWorld* World, const FVector& Impact,
                                                     const EWeaponShellType ShellType, const int32 CalibreMm,
                                                     const int32 OwningPlayer)
{
	return KnockDownInRadius(World, Impact, GetRadius(ShellType, CalibreMm), OwningPlayer,
	                         UHEShellKnockdownSettings::Get()->bHitsFriendlyInfantry, true);
}

FHEShellKnockdownResult FHEShellKnockdown::KnockDownInRadius(UWorld* World, const FVector& Impact,
                                                              const float RadiusCm, const int32 OwningPlayer,
                                                              const bool bIncludeFriendlies,
                                                              const bool bTrenchWallsShield)
{
	FHEShellKnockdownResult Result;
	Result.RadiusCm = RadiusCm;
	if (Result.RadiusCm <= 0.f || not IsValid(World))
	{
		return Result;
	}
	const UHEShellKnockdownSettings* Settings = UHEShellKnockdownSettings::Get();
	FCollisionObjectQueryParams ObjectParams;
	ObjectParams.AddObjectTypesToQuery(COLLISION_OBJ_PLAYER);
	ObjectParams.AddObjectTypesToQuery(COLLISION_OBJ_ENEMY);
	const FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(RTS_HEShellKnockdown), false);
	TArray<FOverlapResult> Overlaps;
	World->OverlapMultiByObjectType(Overlaps, Impact, FQuat::Identity, ObjectParams,
	                                FCollisionShape::MakeSphere(Result.RadiusCm), QueryParams);

	// The shell's splash damage lands a moment later (async); a soldier it kills simply stops his fall.
	TSet<const ASquadUnit*> SeenSoldiers;
	TMap<ASquadController*, TArray<ASquadUnit*>> SoldiersBySquad;
	for (const FOverlapResult& Overlap : Overlaps)
	{
		ASquadUnit* Soldier = Cast<ASquadUnit>(Overlap.GetActor());
		if (not IsValid(Soldier) || SeenSoldiers.Contains(Soldier))
		{
			continue;
		}
		SeenSoldiers.Add(Soldier);
		if (not Soldier->IsUnitAlive() || not Soldier->GetHasSquadController() ||
			not FInfantryKnockdown::GetIsSoldierInTheOpen(*Soldier))
		{
			continue;
		}
		if (not bIncludeFriendlies && not FRTSPlayers::AreHostile(OwningPlayer, Soldier->GetOwningPlayer()))
		{
			continue;
		}
		const FVector SoldierLocation = Soldier->GetActorLocation();
		if (FMath::Abs(SoldierLocation.Z - Impact.Z) > Settings->MaxHeightDifferenceCm ||
			FVector::Dist2D(SoldierLocation, Impact) > Result.RadiusCm)
		{
			continue;
		}
		if (bTrenchWallsShield && FTrenchBlastShield::GetIsShielded(*Soldier, Impact))
		{
			continue;
		}
		++Result.SoldiersReached;
		SoldiersBySquad.FindOrAdd(Soldier->GetSquadControllerChecked()).Add(Soldier);
	}
	if (SoldiersBySquad.IsEmpty())
	{
		return Result;
	}
	Result.SoldiersKnockedDown = FInfantryKnockdown::KnockDownSquads(SoldiersBySquad, Impact);
	UE_LOG(LogRTSHEShellKnockdown, Verbose, TEXT("RTS_HE_KNOCKDOWN owner=%d radius_cm=%.0f reached=%d "
		       "knocked=%d"), OwningPlayer, Result.RadiusCm, Result.SoldiersReached,
	       Result.SoldiersKnockedDown);
	return Result;
}
