// Copyright (C) Bas Blokzijl - All rights reserved.

#include "VehicleDeathBlast.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"

#include "Components/SkeletalMeshComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "VehicleDeathBlastSettings.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/Behaviours/Derived/Suppression/InfantryKnockdown.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Weapons/WeaponData/FRTSWeaponHelpers/FRTSWeaponHelpers.h"

DEFINE_LOG_CATEGORY(LogRTSDeathBlast);

namespace VehicleDeathBlastPrivate
{
	// A sliver of damage is not worth a hit: the edge of the reach only knocks soldiers over.
	constexpr float MinDamage = 0.5f;

	struct FBlastVictim
	{
		TWeakObjectPtr<ASquadUnit> Soldier;
		float DistanceOutsideHullCm = 0.f;
	};
}

FVehicleDeathBlastParams FVehicleDeathBlast::MakeParams(const float VehicleSizeCm, const bool bExplosiveDeath)
{
	const UVehicleDeathBlastSettings* Settings = UVehicleDeathBlastSettings::Get();
	const float SizeAlpha = Settings->GetSizeAlpha(VehicleSizeCm);
	const float ExplosiveScale = bExplosiveDeath ? Settings->ExplosiveDeathMultiplier : 1.f;
	FVehicleDeathBlastParams Params;
	Params.VehicleSizeCm = VehicleSizeCm;
	Params.ReachCm = FMath::Lerp(Settings->SmallVehicleReachCm, Settings->LargeVehicleReachCm, SizeAlpha) *
		ExplosiveScale;
	Params.HullEdgeDamage = FMath::Lerp(Settings->SmallVehicleDamage, Settings->LargeVehicleDamage, SizeAlpha) *
		ExplosiveScale;
	return Params;
}

FBox FVehicleDeathBlast::GetHullFootprint(const ATankMaster& Vehicle, FTransform& OutYawFrame)
{
	OutYawFrame = FTransform(FRotator(0.f, Vehicle.GetActorRotation().Yaw, 0.f), Vehicle.GetActorLocation());
	if (const USkeletalMeshComponent* ChassisMesh = Vehicle.GetTankMesh())
	{
		const FBox HullBox = ChassisMesh->CalcBounds(
			ChassisMesh->GetComponentTransform().GetRelativeTransform(OutYawFrame)).GetBox();
		if (HullBox.IsValid)
		{
			return HullBox;
		}
	}
	// No chassis mesh: the actor's bounds, as an axis-aligned box around its centre.
	FVector Origin;
	FVector Extent;
	Vehicle.GetActorBounds(true, Origin, Extent);
	return FBox(-Extent, Extent);
}

float FVehicleDeathBlast::GetDistanceOutsideFootprint(const FBox& Footprint, const FTransform& YawFrame,
                                                      const FVector& Point)
{
	const FVector Local = YawFrame.InverseTransformPosition(Point);
	const float OutsideX = FMath::Max3(Footprint.Min.X - Local.X, 0.0, Local.X - Footprint.Max.X);
	const float OutsideY = FMath::Max3(Footprint.Min.Y - Local.Y, 0.0, Local.Y - Footprint.Max.Y);
	return FMath::Sqrt(OutsideX * OutsideX + OutsideY * OutsideY);
}

FVehicleDeathBlastResult FVehicleDeathBlast::Explode(ATankMaster& Vehicle, const bool bExplosiveDeath)
{
	using namespace VehicleDeathBlastPrivate;
	FVehicleDeathBlastResult Result;
	const UVehicleDeathBlastSettings* Settings = UVehicleDeathBlastSettings::Get();
	UWorld* World = Vehicle.GetWorld();
	const URTSComponent* VehicleRTSComponent = Vehicle.GetRTSComponent();
	if (not Settings->bEnabled || not IsValid(World) || not IsValid(VehicleRTSComponent))
	{
		return Result;
	}
	// A client hurts and knocks down nobody by itself: the blast is the host's.
	if (FRTSNetRole::GetIsConnectedClient(World))
	{
		return Result;
	}
	const int32 VehicleOwner = VehicleRTSComponent->GetOwningPlayer();
	FTransform YawFrame;
	const FBox Footprint = GetHullFootprint(Vehicle, YawFrame);
	const FVector FootprintSize = Footprint.GetSize();
	Result.Params = MakeParams((FootprintSize.X + FootprintSize.Y) * 0.5f, bExplosiveDeath);
	const FVehicleDeathBlastVariant& Variant = Vehicle.GetDeathBlastVariant();
	Result.Params.ReachCm *= Variant.ReachMultiplier;
	Result.Params.HullEdgeDamage *= Variant.DamageMultiplier;
	const FVehicleDeathBlastParams& Params = Result.Params;
	if (Params.ReachCm <= 0.f)
	{
		return Result;
	}
	const FVector Epicenter = YawFrame.TransformPosition(Footprint.GetCenter());

	// One sphere around the whole hull; the hull-edge distance below trims it to the real reach.
	const float HullRadius = FVector2D(FootprintSize.X, FootprintSize.Y).Size() * 0.5f;
	FCollisionObjectQueryParams ObjectParams;
	ObjectParams.AddObjectTypesToQuery(COLLISION_OBJ_PLAYER);
	ObjectParams.AddObjectTypesToQuery(COLLISION_OBJ_ENEMY);
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(RTS_VehicleDeathBlast), false, &Vehicle);
	TArray<FOverlapResult> Overlaps;
	World->OverlapMultiByObjectType(Overlaps, Epicenter, FQuat::Identity, ObjectParams,
	                                FCollisionShape::MakeSphere(HullRadius + Params.ReachCm), QueryParams);

	TSet<const ASquadUnit*> SeenSoldiers;
	TArray<FBlastVictim> Victims;
	for (const FOverlapResult& Overlap : Overlaps)
	{
		ASquadUnit* Soldier = Cast<ASquadUnit>(Overlap.GetActor());
		if (not IsValid(Soldier) || SeenSoldiers.Contains(Soldier))
		{
			continue;
		}
		SeenSoldiers.Add(Soldier);
		if (not Soldier->IsUnitAlive() || not FInfantryKnockdown::GetIsSoldierInTheOpen(*Soldier))
		{
			continue;
		}
		if (not Settings->bHitsFriendlyInfantry && not FRTSPlayers::AreHostile(VehicleOwner, Soldier->GetOwningPlayer()))
		{
			continue;
		}
		const FVector SoldierLocation = Soldier->GetActorLocation();
		if (FMath::Abs(SoldierLocation.Z - Epicenter.Z) > Settings->MaxHeightDifferenceCm)
		{
			continue;
		}
		const float DistanceOutsideHull = GetDistanceOutsideFootprint(Footprint, YawFrame, SoldierLocation);
		if (DistanceOutsideHull > Params.ReachCm)
		{
			continue;
		}
		Victims.Add({Soldier, DistanceOutsideHull});
	}

	// Damage first: the soldiers it kills are thrown by the blast (FRTSBlastDamageEvent), the rest are knocked over.
	TMap<ASquadController*, TArray<ASquadUnit*>> SurvivorsBySquad;
	for (const FBlastVictim& Victim : Victims)
	{
		ASquadUnit* Soldier = Victim.Soldier.Get();
		if (not IsValid(Soldier))
		{
			continue;
		}
		++Result.SoldiersHit;
		const float Closeness = 1.f - FMath::Clamp(Victim.DistanceOutsideHullCm / Params.ReachCm, 0.f, 1.f);
		const float Damage = Params.HullEdgeDamage * FMath::Pow(Closeness, Settings->DamageFalloffExponent);
		if (Damage >= MinDamage)
		{
			FRTSBlastDamageEvent DamageEvent = FRTSWeaponHelpers::MakeBlastDamageEvent(ERTSDamageType::Kinetic,
				Epicenter);
			Soldier->TakeDamage(Damage, DamageEvent, Vehicle.GetInstigatorController(), &Vehicle);
			Result.TotalDamage += Damage;
		}
		if (not IsValid(Soldier) || not Soldier->IsUnitAlive())
		{
			++Result.SoldiersKilled;
			continue;
		}
		if (Settings->bKnockDownSoldiers && Soldier->GetHasSquadController())
		{
			SurvivorsBySquad.FindOrAdd(Soldier->GetSquadControllerChecked()).Add(Soldier);
		}
	}

	Result.SoldiersKnockedDown = FInfantryKnockdown::KnockDownSquads(SurvivorsBySquad, Epicenter);

	UE_LOG(LogRTSDeathBlast, Log, TEXT("RTS_DEATH_BLAST vehicle=%s owner=%d size_cm=%.0f explosive=%d reach_cm=%.0f "
		       "edge_damage=%.1f hit=%d killed=%d knocked=%d damage=%.1f"), *Vehicle.GetName(), VehicleOwner,
	       Params.VehicleSizeCm, bExplosiveDeath ? 1 : 0, Params.ReachCm, Params.HullEdgeDamage, Result.SoldiersHit,
	       Result.SoldiersKilled, Result.SoldiersKnockedDown, Result.TotalDamage);
	return Result;
}
