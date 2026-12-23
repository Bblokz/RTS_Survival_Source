// Copyright (C) Bas Blokzijl - All rights reserved.

// Gun runs of an aircraft whose cannon is built to kill a tank in one pass (the Ho 229's twin MK 108, the Il-2's
// twin VYa-23): where the dive starts, which vehicle the guns are held on and whether it turns back at once. Nothing
// here changes an aircraft without such a cannon.
#include "RTS_Survival/Units/Aircraft/AircraftMaster/AAircraftMaster.h"

#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/DamageType.h"
#include "Sound/SoundBase.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/CollisionSetup/RTSPlayerCollision.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Weapons/AircraftWeapon/AircraftStrafeGun/WeaponStateAircraftStrafeGun.h"
#include "RTS_Survival/Weapons/AircraftWeapon/AircraftWeapon.h"

namespace AircraftCannonRunPrivate
{
	// The dive starts about 57 m out (the planner ends the run-in at 1.15 times the minimum distance): at 30-45 m/s that
	// is 1.2 s of fire or more, over 24 rounds of both guns.
	constexpr float MinDiveDistanceCm = 5000.f;
	constexpr float RunInEndShareOfMinDiveDistance = 1.15f;
	constexpr float MaxToMinDiveDistance = 1.5f;
	// From a high cruise it starts further out still, so the target lies within the guns' depression below the nose.
	constexpr float MaxTargetBelowNoseDeg = 32.f;
	// The same dive as every strafe: bottom at 10 m, close to the target, with a long gentle pull-out.
	constexpr float PullOutHeightCm = 1000.f;
	constexpr float MinDiveStrength = 6.f;
	constexpr float MinRecoveryLengthAdditionCm = 2500.f;

	// A vehicle this close to the marked point is what the player meant to hit.
	constexpr float MarkedVehicleRadiusCm = 1500.f;
	// Vehicles this close to it, on any side, stand with that one: the second aircraft of a pair takes one of these.
	constexpr float MarkedGroupRadiusCm = 2500.f;
	// Once chosen it stays the target while it drives up to this far from the mark.
	constexpr float MaxFollowDistanceCm = 6000.f;
	// Vehicles this far off the strafe line, or past its ends, are still part of the run.
	constexpr float RunMarginCm = 1200.f;
	// The aim may lie this far outside the gun cone: the rounds then still land on the hull.
	constexpr float GunConeToleranceDeg = 2.f;

	const ATankMaster* GetVehicleOfOverlap(const AActor* OverlapActor)
	{
		for (; IsValid(OverlapActor); OverlapActor = OverlapActor->GetAttachParentActor())
		{
			if (const ATankMaster* const Vehicle = Cast<ATankMaster>(OverlapActor))
			{
				return Vehicle;
			}
		}
		return nullptr;
	}
}

const FTankKillerCannon* AAircraftMaster::CannonRun_FindTankKillerCannon() const
{
	if (not IsValid(M_AircraftWeapon))
	{
		return nullptr;
	}
	for (const UWeaponState* const Weapon : M_AircraftWeapon->GetWeapons())
	{
		if (not IsValid(Weapon) || not Weapon->IsA<UWeaponStateAircraftStrafeGun>())
		{
			continue;
		}
		if (const FTankKillerCannon* const Cannon = UWeaponStateAircraftStrafeGun::FindTankKillerCannon(
			Weapon->GetRawWeaponData().WeaponName))
		{
			return Cannon;
		}
	}
	return nullptr;
}

FAircraftAttackMoveSettings AAircraftMaster::CannonRun_GetPlannedAttackSettings(
	const FVector& StartLocation,
	const FVector& TargetLocation) const
{
	using namespace AircraftCannonRunPrivate;
	FAircraftAttackMoveSettings Settings = M_AircraftMovementSettings.AttackMoveSettings;
	const FTankKillerCannon* const Cannon = CannonRun_FindTankKillerCannon();
	if (Cannon == nullptr)
	{
		return Settings;
	}
	const float Height = FMath::Max(StartLocation.Z - TargetLocation.Z, 0.f);
	const float GunAngleDistance = Height / FMath::Tan(FMath::DegreesToRadians(MaxTargetBelowNoseDeg))
		/ RunInEndShareOfMinDiveDistance;
	Settings.AttackDiveRange.X = FMath::Max3(static_cast<float>(Settings.AttackDiveRange.X), MinDiveDistanceCm,
	                                         GunAngleDistance);
	Settings.AttackDiveRange.Y = FMath::Max(Settings.AttackDiveRange.Y,
	                                        Settings.AttackDiveRange.X * MaxToMinDiveDistance);
	Settings.MinDiveHeightAboveTarget = FMath::Max(Settings.MinDiveHeightAboveTarget, PullOutHeightCm);
	Settings.DeltaAttackHeight = FMath::Max(Settings.DeltaAttackHeight, Height - PullOutHeightCm);
	Settings.AttackDive_DiveStrength = FMath::Max(Settings.AttackDive_DiveStrength, MinDiveStrength);
	Settings.AttackDive_RecoveryLengthAddition = FMath::Max(Settings.AttackDive_RecoveryLengthAddition,
	                                                        MinRecoveryLengthAdditionCm);
	if (Cannon->bReturnsAtOnce)
	{
		// It pulls out halfway, on an attack order as on a strafe: held to the end, one dive on an order fired nearly
		// twice the rounds, the last of them point blank, and a pair destroyed a Tiger in one pass.
		Settings.AttackDive_RecoveryStrength = FMath::Max(Settings.AttackDive_RecoveryStrength,
		                                                  Settings.AttackDive_DiveStrength);
	}
	return Settings;
}

FVector AAircraftMaster::CannonRun_ChooseRunStart(const FVector& MarkedLocation)
{
	using namespace AircraftCannonRunPrivate;
	if (not CannonRun_GetHasTankKillerCannon())
	{
		return MarkedLocation;
	}
	// Planned again when the approach ends: the vehicle chosen then stays the target unless it is gone.
	AActor* Vehicle = M_StrafeState.GunTarget.Get();
	const bool bKeepsVehicle = RTSFunctionLibrary::RTSIsValid(Vehicle)
		&& FVector::Dist2D(Vehicle->GetActorLocation(), MarkedLocation) <= MaxFollowDistanceCm;
	if (not bKeepsVehicle)
	{
		const bool bLostVehicle = not M_StrafeState.GunTarget.IsExplicitlyNull();
		Vehicle = CannonRun_FindVehicle(MarkedLocation, MarkedVehicleRadiusCm, false);
		// The other aircraft of the pair has this one, or destroyed it already: take one beside it
		// or further along the run.
		if (IsValid(Vehicle) ? CannonRun_GetIsTargetOfOtherAircraft(*Vehicle) : bLostVehicle)
		{
			Vehicle = CannonRun_FindVehicle(MarkedLocation, MaxFollowDistanceCm, false);
		}
		M_StrafeState.GunTarget = Vehicle;
	}
	return IsValid(Vehicle) ? Vehicle->GetActorLocation() : MarkedLocation;
}

bool AAircraftMaster::CannonRun_TryPickNextRun()
{
	const FTankKillerCannon* const Cannon = CannonRun_FindTankKillerCannon();
	if (Cannon == nullptr || not Cannon->bReturnsAtOnce)
	{
		return false;
	}
	AActor* const Enemy = CannonRun_FindNextEnemy();
	if (not IsValid(Enemy))
	{
		return false;
	}
	M_StrafeState.NextRunStartLocation = Enemy->GetActorLocation();
	M_StrafeState.GunTarget = Cast<ATankMaster>(Enemy);
	return true;
}

AActor* AAircraftMaster::CannonRun_FindNextEnemy() const
{
	using namespace AircraftCannonRunPrivate;
	if (not IsValid(RTSComponent))
	{
		return nullptr;
	}
	const int32 Player = RTSComponent->GetOwningPlayer();
	AActor* Best = nullptr;
	int32 BestRank = 0;
	float BestDistance = TNumericLimits<float>::Max();
	for (const FOverlapResult& Overlap :
	     CannonRun_OverlapHostiles(M_StrafeState.StrafeStartLocation, M_StrafeState.StrafeEndLocation))
	{
		const ATankMaster* const Vehicle = GetVehicleOfOverlap(Overlap.GetActor());
		AActor* const Enemy = Vehicle != nullptr
			                      ? const_cast<ATankMaster*>(Vehicle)
			                      : static_cast<AActor*>(Cast<ASquadUnit>(Overlap.GetActor()));
		if (Enemy == nullptr || Enemy == Best || not RTSFunctionLibrary::RTSIsVisibleTarget(Enemy, Player)
			|| not FRTSPlayerCollision::IsHitDamageableByPlayer(Overlap.GetActor(), Overlap.GetComponent(), Player))
		{
			continue;
		}
		const int32 Rank = Vehicle == nullptr ? 1 : CannonRun_GetIsTargetOfOtherAircraft(*Vehicle) ? 2 : 3;
		const float Distance = FVector::Dist2D(Enemy->GetActorLocation(), M_StrafeState.StrafeStartLocation);
		if (Rank > BestRank || (Rank == BestRank && Distance < BestDistance))
		{
			Best = Enemy;
			BestRank = Rank;
			BestDistance = Distance;
		}
	}
	return Best;
}

TArray<FOverlapResult> AAircraftMaster::CannonRun_OverlapHostiles(const FVector& Start, const FVector& End) const
{
	using namespace AircraftCannonRunPrivate;
	FCollisionObjectQueryParams ObjectQueryParams;
	FRTSPlayerCollision::AddObjectTypesForOverlapLogic(
		ObjectQueryParams, FRTSPlayerCollision::GetOverlapLogicForHostilesOf(RTSComponent->GetOwningPlayer()));
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(AircraftCannonRunVehicles), false, this);
	const float Radius = FVector::Dist2D(Start, End) * 0.5f + FMath::Max(RunMarginCm * UE_SQRT_2, MarkedGroupRadiusCm);
	TArray<FOverlapResult> Overlaps;
	GetWorld()->OverlapMultiByObjectType(Overlaps, FVector(FVector2D(Start + End) * 0.5f, Start.Z), FQuat::Identity,
	                                     ObjectQueryParams, FCollisionShape::MakeSphere(Radius), QueryParams);
	return Overlaps;
}

bool AAircraftMaster::CannonRun_TryHoldGunsOnVehicle()
{
	if (not CannonRun_GetHasTankKillerCannon())
	{
		return false;
	}
	AActor* Vehicle = M_StrafeState.GunTarget.Get();
	if (not RTSFunctionLibrary::RTSIsValid(Vehicle) || not CannonRun_GetIsInReachOfGuns(*Vehicle))
	{
		Vehicle = CannonRun_FindVehicle(M_StrafeState.ActiveLerpStartLocation, TNumericLimits<float>::Max(), true);
		M_StrafeState.GunTarget = Vehicle;
	}
	if (not IsValid(Vehicle))
	{
		return false;
	}
	M_AircraftAttackData.TargetLocation = UWeaponStateAircraftStrafeGun::GetAimPointOnVehicle(*Vehicle, GetActorLocation());
	Strafe_UpdateWeaponTargetLocation();
	return true;
}

void AAircraftMaster::CannonRun_FollowDrivingVehicle(FAircraftPath& Path, const float DeltaTime) const
{
	const AActor* const Vehicle = M_StrafeState.bM_IsStrafing
		                              ? M_StrafeState.GunTarget.Get()
		                              : M_AircraftAttackData.bM_IsAttackGround
		                              ? nullptr
		                              : M_AircraftAttackData.TargetActor.Get();
	if (not IsValid(Vehicle) || not Vehicle->IsA<ATankMaster>() || not CannonRun_GetHasTankKillerCannon())
	{
		return;
	}
	if (Path.GetIsFlyingDiveSegment())
	{
		const FVector Velocity = Vehicle->GetVelocity();
		Path.ShiftPointsAhead(FVector(Velocity.X, Velocity.Y, 0.f) * DeltaTime);
		return;
	}
	Path.ReaimRunInEnd(GetActorLocation(), Vehicle->GetActorLocation());
}

AActor* AAircraftMaster::CannonRun_FindVehicle(
	const FVector& Location,
	const float MaxDistance,
	const bool bOnlyInReachOfGuns) const
{
	using namespace AircraftCannonRunPrivate;
	if (not IsValid(GetWorld()) || not IsValid(RTSComponent))
	{
		return nullptr;
	}
	const int32 Player = RTSComponent->GetOwningPlayer();
	const FVector2D RunStart(M_StrafeState.StrafeStartLocation);
	const FVector2D RunEnd(Strafe_GetNextRunEndLocation());
	const FVector2D RunDirection = (RunEnd - RunStart).GetSafeNormal();
	const float RunLength = FVector2D::Distance(RunStart, RunEnd);

	const ATankMaster* Best = nullptr;
	float BestDistance = TNumericLimits<float>::Max();
	bool bIsBestTaken = true;
	for (const FOverlapResult& Overlap :
	     CannonRun_OverlapHostiles(FVector(RunStart, Location.Z), FVector(RunEnd, Location.Z)))
	{
		const ATankMaster* const Vehicle = GetVehicleOfOverlap(Overlap.GetActor());
		if (Vehicle == nullptr || Vehicle == Best || not RTSFunctionLibrary::RTSIsValid(const_cast<ATankMaster*>(Vehicle))
			|| not FRTSPlayerCollision::IsHitDamageableByPlayer(Overlap.GetActor(), Overlap.GetComponent(), Player))
		{
			continue;
		}
		const FVector2D VehicleLocation(Vehicle->GetActorLocation());
		const FVector2D FromStart = VehicleLocation - RunStart;
		const float Along = FVector2D::DotProduct(FromStart, RunDirection);
		const float Aside = FMath::Abs(FVector2D::CrossProduct(RunDirection, FromStart));
		const float Distance = FVector2D::Distance(VehicleLocation, FVector2D(Location));
		const bool bIsOnRun = Along >= -RunMarginCm && Along <= RunLength + RunMarginCm && Aside <= RunMarginCm;
		// Before the dive the run can still be turned to a vehicle beside it.
		const bool bIsInMarkedGroup = not bOnlyInReachOfGuns && Distance <= MarkedGroupRadiusCm;
		if ((not bIsOnRun && not bIsInMarkedGroup) || Distance > MaxDistance
			|| (bOnlyInReachOfGuns && not CannonRun_GetIsInReachOfGuns(*Vehicle)))
		{
			continue;
		}
		const bool bIsTaken = CannonRun_GetIsTargetOfOtherAircraft(*Vehicle);
		if (bIsTaken == bIsBestTaken ? Distance < BestDistance : bIsBestTaken)
		{
			Best = Vehicle;
			BestDistance = Distance;
			bIsBestTaken = bIsTaken;
		}
	}
	return const_cast<ATankMaster*>(Best);
}

bool AAircraftMaster::CannonRun_GetIsInReachOfGuns(const AActor& Vehicle) const
{
	using namespace AircraftStrafeGunSettings;
	using namespace AircraftCannonRunPrivate;
	const FRotator BelowNose = GetActorRotation().UnrotateVector(
		Vehicle.GetActorLocation() - GetActorLocation()).Rotation();
	return FMath::Abs(BelowNose.Yaw) <= MaxYawFromNoseDeg + GunConeToleranceDeg
		&& -BelowNose.Pitch <= MaxDepressionBelowNoseDeg + GunConeToleranceDeg;
}

bool AAircraftMaster::CannonRun_GetIsTargetOfOtherAircraft(const AActor& Vehicle) const
{
	for (TActorIterator<AAircraftMaster> It(GetWorld()); It; ++It)
	{
		if (*It != this && It->M_StrafeState.GunTarget == &Vehicle && IsValid(It->RTSComponent)
			&& It->RTSComponent->GetOwningPlayer() == RTSComponent->GetOwningPlayer())
		{
			return true;
		}
	}
	return false;
}
