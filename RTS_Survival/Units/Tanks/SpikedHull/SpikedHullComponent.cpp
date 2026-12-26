// Copyright (C) Bas Blokzijl - All rights reserved.

#include "SpikedHullComponent.h"

#include "Components/SkeletalMeshComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "RTS_Survival/Game/GameState/GameUnitManager/GameUnitManager.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/FieldConstructionAbilityComponent/FieldConstructionActor/FieldConstruction.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Weapons/WeaponData/FRTSWeaponHelpers/FRTSWeaponHelpers.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSSpikedHull, Log, All);

namespace SpikedHullStatics
{
	// Soldiers further above or below the hull's origin (a roof, a bridge) do not touch it.
	constexpr float MaxHeightDifferenceCm = 300.f;
}

USpikedHullComponent::USpikedHullComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void USpikedHullComponent::BeginPlay()
{
	Super::BeginPlay();
	M_Tank = Cast<ATankMaster>(GetOwner());
	UWorld* World = GetWorld();
	if (not GetIsValidTank() || not IsValid(World) || FRTSNetRole::GetIsConnectedClient(World))
	{
		return;
	}
	World->GetTimerManager().SetTimer(
		M_CheckTimer, this, &USpikedHullComponent::CheckSpikes, M_CheckIntervalSeconds, true);
}

void USpikedHullComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_CheckTimer);
	}
	M_NextRamSecondsByTarget.Empty();
	Super::EndPlay(EndPlayReason);
}

bool USpikedHullComponent::GetRamBreaksHeavyWalls(const AActor* const Actor)
{
	if (not IsValid(Actor))
	{
		return false;
	}
	const USpikedHullComponent* const SpikedHull = Actor->FindComponentByClass<USpikedHullComponent>();
	return IsValid(SpikedHull) && SpikedHull->bM_RamBreaksHeavyWalls;
}

bool USpikedHullComponent::GetRamBreaksHouses(const AActor* const Actor)
{
	if (not IsValid(Actor))
	{
		return false;
	}
	const USpikedHullComponent* const SpikedHull = Actor->FindComponentByClass<USpikedHullComponent>();
	return IsValid(SpikedHull) && SpikedHull->bM_RamBreaksHouses;
}

bool USpikedHullComponent::GetIsValidTank() const
{
	if (M_Tank.IsValid())
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, "M_Tank", "GetIsValidTank", GetOwner());
	return false;
}

void USpikedHullComponent::CheckSpikes()
{
	if (not GetIsValidTank() || not M_Tank->IsUnitAlive())
	{
		return;
	}
	if (not M_Footprint.GetIsValid())
	{
		// The chassis has no bodies until it is set up; a later check measures again.
		M_Footprint = RTSVehicleFootprint::BuildFromChassisMesh(M_Tank->GetTankMesh());
		if (not M_Footprint.GetIsValid())
		{
			return;
		}
	}
	const URTSComponent* RTSComponent = M_Tank->GetRTSComponent();
	if (not IsValid(RTSComponent))
	{
		return;
	}
	const uint8 HostileMask = FRTSPlayers::GetHostileMask(RTSComponent->GetOwningPlayer());
	const FVector2D Forward = FVector2D(M_Tank->GetActorForwardVector()).GetSafeNormal();
	if (HostileMask == 0 || Forward.IsNearlyZero())
	{
		return;
	}
	const FVector2D HullCenter = M_Footprint.GetWorldCenter(FVector2D(M_Tank->GetActorLocation()), Forward);
	DamageTouchingSoldiers(HostileMask, HullCenter, Forward);
	RamLightVehicles(HostileMask, HullCenter, Forward);
	if (M_bClearsObstacles)
	{
		ClearObstacles(HullCenter, Forward);
	}
}

void USpikedHullComponent::ClearObstacles(const FVector2D& HullCenter, const FVector2D& Forward)
{
	const float HalfDepth = 0.5f * M_ContactReachCm;
	const FVector2D Front = HullCenter + Forward * (M_Footprint.HalfLength + HalfDepth);
	const FVector Centre(Front.X, Front.Y, M_Tank->GetActorLocation().Z);
	const FQuat Rotation(FVector::UpVector, FMath::Atan2(Forward.Y, Forward.X));
	TArray<FOverlapResult> Overlaps;
	GetWorld()->OverlapMultiByObjectType(Overlaps, Centre, Rotation,
	                                     FCollisionObjectQueryParams(FCollisionObjectQueryParams::AllObjects),
	                                     FCollisionShape::MakeBox(FVector(HalfDepth, M_Footprint.HalfWidth, 200.f)));
	TSet<AFieldConstruction*> Obstacles;
	for (const FOverlapResult& Overlap : Overlaps)
	{
		AFieldConstruction* const Piece = Cast<AFieldConstruction>(Overlap.GetActor());
		// A broken piece keeps overlapping while it collapses.
		if (not IsValid(Piece) || Piece->GetCurrentHealth() <= 0.f)
		{
			continue;
		}
		const FString ClassName = Piece->GetClass()->GetName();
		if (ClassName.Contains(TEXT("Hedgehog")) || ClassName.Contains(TEXT("Wire")))
		{
			Obstacles.Add(Piece);
		}
	}
	for (AFieldConstruction* const Piece : Obstacles)
	{
		UE_LOG(LogRTSSpikedHull, Log, TEXT("RTS_SPIKED_CLEAR %s broke %s"), *GetNameSafe(M_Tank.Get()),
		       *GetNameSafe(Piece));
		constexpr float LethalDamage = 1000000.f;
		FDamageEvent DamageEvent = FRTSWeaponHelpers::MakeBasicDamageEvent(ERTSDamageType::Kinetic);
		static_cast<AActor*>(Piece)->TakeDamage(
			LethalDamage, DamageEvent, M_Tank->GetInstigatorController(), M_Tank.Get());
	}
}

void USpikedHullComponent::DamageTouchingSoldiers(const uint8 HostileMask, const FVector2D& HullCenter,
                                                  const FVector2D& Forward)
{
	UGameUnitManager* UnitManager = FRTS_Statics::GetGameUnitManager(this);
	const float Damage = M_ContactDamagePerSecond * M_CheckIntervalSeconds;
	if (not IsValid(UnitManager) || Damage <= 0.f)
	{
		return;
	}
	const FVector2D Right(-Forward.Y, Forward.X);
	const float HullZ = M_Tank->GetActorLocation().Z;
	// Killing a soldier removes him from the unit manager's arrays, so collect first.
	TArray<ASquadUnit*, TInlineAllocator<16>> Touching;
	for (int32 Player = RTSPlayers::HumanPlayer; Player <= RTSPlayers::MaxPlayers; ++Player)
	{
		if (not FRTSPlayers::IsPlayerInMask(Player, HostileMask))
		{
			continue;
		}
		for (ASquadUnit* const Soldier : UnitManager->GetSquadUnitsOfPlayerView(static_cast<uint8>(Player)))
		{
			if (not IsValid(Soldier) || not Soldier->IsUnitAlive())
			{
				continue;
			}
			const FVector Location = Soldier->GetActorLocation();
			const FVector2D Offset = FVector2D(Location) - HullCenter;
			if (FMath::Abs(Location.Z - HullZ) <= SpikedHullStatics::MaxHeightDifferenceCm
				&& FMath::Abs(FVector2D::DotProduct(Offset, Forward)) <= M_Footprint.HalfLength + M_ContactReachCm
				&& FMath::Abs(FVector2D::DotProduct(Offset, Right)) <= M_Footprint.HalfWidth + M_ContactReachCm)
			{
				Touching.Add(Soldier);
			}
		}
	}
	for (ASquadUnit* const Soldier : Touching)
	{
		if (not IsValid(Soldier) || not Soldier->IsUnitAlive())
		{
			continue;
		}
		FDamageEvent DamageEvent = FRTSWeaponHelpers::MakeBasicDamageEvent(ERTSDamageType::Kinetic);
		Soldier->TakeDamage(Damage, DamageEvent, M_Tank->GetInstigatorController(), M_Tank.Get());
		M_TotalContactDamage += Damage;
	}
}

void USpikedHullComponent::RamLightVehicles(const uint8 HostileMask, const FVector2D& HullCenter,
                                            const FVector2D& Forward)
{
	const FVector2D Velocity(M_Tank->GetVelocity());
	M_RamVelocity = Velocity.SizeSquared() > M_PreviousVelocity.SizeSquared() ? Velocity : M_PreviousVelocity;
	M_PreviousVelocity = Velocity;
	UGameUnitManager* UnitManager = FRTS_Statics::GetGameUnitManager(this);
	if (not IsValid(UnitManager) || M_RamDamage <= 0.f
		|| M_RamVelocity.SizeSquared() < FMath::Square(M_RamMinSpeed))
	{
		return;
	}
	TArray<ATankMaster*, TInlineAllocator<8>> Targets;
	for (int32 Player = RTSPlayers::HumanPlayer; Player <= RTSPlayers::MaxPlayers; ++Player)
	{
		if (not FRTSPlayers::IsPlayerInMask(Player, HostileMask))
		{
			continue;
		}
		for (ATankMaster* const Vehicle : UnitManager->GetTanksOfPlayerView(static_cast<uint8>(Player)))
		{
			Targets.Add(Vehicle);
		}
	}
	for (ATankMaster* const Target : Targets)
	{
		if (IsValid(Target) && Target->IsUnitAlive())
		{
			TryRam(*Target, HullCenter, Forward);
		}
	}
}

void USpikedHullComponent::TryRam(ATankMaster& Target, const FVector2D& HullCenter, const FVector2D& Forward)
{
	const FVector2D ToTarget = FVector2D(Target.GetActorLocation()) - HullCenter;
	const float Distance = ToTarget.Size();
	// Nothing further than two large hulls can be in reach; skip the measuring.
	constexpr float BroadphaseCm = 1500.f;
	const URTSComponent* TargetRTSComponent = Target.GetRTSComponent();
	if (Distance > BroadphaseCm || Distance <= UE_KINDA_SMALL_NUMBER || not IsValid(TargetRTSComponent))
	{
		return;
	}
	const ETankSubtype Subtype = TargetRTSComponent->GetSubtypeAsTankSubtype();
	if (not Global_GetIsLightTank(Subtype) && not Global_GetIsArmoredCar(Subtype))
	{
		return;
	}
	const FVector2D Direction = ToTarget / Distance;
	// Head-on or raking past: the hulls are closest just after the centres have passed, so only a target well behind
	// the direction of travel (a tank driving away from its neighbour) does not count.
	constexpr float BehindCosine = -0.5f;
	if (FVector2D::DotProduct(M_RamVelocity.GetSafeNormal(), Direction) < BehindCosine)
	{
		return;
	}
	const FRTSVehicleFootprint TargetFootprint = RTSVehicleFootprint::BuildFromChassisMesh(Target.GetTankMesh());
	const FVector2D TargetForward = FVector2D(Target.GetActorForwardVector()).GetSafeNormal();
	if (not TargetFootprint.GetIsValid() || TargetForward.IsNearlyZero())
	{
		return;
	}
	const float Gap = Distance - M_Footprint.GetReachAlong(Forward, Direction)
		- TargetFootprint.GetReachAlong(TargetForward, -Direction);
	const float NowSeconds = GetWorld()->GetTimeSeconds();
	float& NextRamSeconds = M_NextRamSecondsByTarget.FindOrAdd(&Target);
	if (Gap > M_RamReachCm || NowSeconds < NextRamSeconds)
	{
		return;
	}
	NextRamSeconds = NowSeconds + M_RamCooldownSeconds;
	++M_RamCount;
	UE_LOG(LogRTSSpikedHull, Log, TEXT("RTS_SPIKED_RAM %s rams %s gap_cm=%.0f damage=%.0f"), *M_Tank->GetName(),
	       *Target.GetName(), Gap, M_RamDamage);
	FDamageEvent DamageEvent = FRTSWeaponHelpers::MakeBasicDamageEvent(ERTSDamageType::Kinetic);
	Target.TakeDamage(M_RamDamage, DamageEvent, M_Tank->GetInstigatorController(), M_Tank.Get());
}
