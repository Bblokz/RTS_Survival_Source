// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ElectricArmorComponent.h"

#include "Algo/Copy.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "RTS_Survival/Behaviours/Derived/BehaviourSquadMovement/BehSquadElectroShocked.h"
#include "RTS_Survival/Game/GameState/GameUnitManager/GameUnitManager.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/RTSComponents/ArmorCalculationComponent/AddOnArmorPanels/AddOnArmorPanelsComponent.h"
#include "RTS_Survival/RTSComponents/ArmorComponent/Armor.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Weapons/Turret/CPPTurretsMaster.h"
#include "RTS_Survival/Weapons/WeaponData/FRTSWeaponHelpers/FRTSWeaponHelpers.h"

namespace ElectricArmorStatics
{
	// Soldiers on a roof above or in a cellar below the tank are not shocked.
	constexpr float MaxHeightDifferenceCm = 300.f;
	constexpr float NoDischargeDamageMlt = 1.f;
	// The turret has one plate type for sides and rear. A hit this far off the turret's long axis is on a side.
	constexpr float MinTurretSideSine = 0.5f;
}

UElectricArmorComponent::UElectricArmorComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UElectricArmorComponent::BeginPlay()
{
	Super::BeginPlay();
	M_Tank = Cast<ATankMaster>(GetOwner());
	if (not GetIsValidTank())
	{
		return;
	}
	BeginPlay_FindHullPanels();
	M_StoredCharges = M_MaxCharges;
	BeginPlay_InitTimers();
}

void UElectricArmorComponent::BeginPlay_FindHullPanels()
{
	// A turret can have its own panels component; only the hull's plates carry the charge.
	TInlineComponentArray<UAddOnArmorPanelsComponent*> PanelComponents(M_Tank.Get());
	for (UAddOnArmorPanelsComponent* const PanelComponent : PanelComponents)
	{
		if (IsValid(PanelComponent) && not PanelComponent->GetIsOnTurret())
		{
			M_Panels = PanelComponent;
			return;
		}
	}
}

void UElectricArmorComponent::BeginPlay_InitTimers()
{
	UWorld* World = GetWorld();
	if (not IsValid(World) || FRTSNetRole::GetIsConnectedClient(World))
	{
		return;
	}
	World->GetTimerManager().SetTimer(
		M_ShockTimer, this, &UElectricArmorComponent::ShockNearbyInfantry, M_ShockIntervalSeconds, true);
}

void UElectricArmorComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_ChargeTimer);
		World->GetTimerManager().ClearTimer(M_ShockTimer);
	}
	Super::EndPlay(EndPlayReason);
}

bool UElectricArmorComponent::GetIsValidTank() const
{
	if (M_Tank.IsValid())
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(this, "M_Tank", "GetIsValidTank", this);
	return false;
}

bool UElectricArmorComponent::GetIsValidPanels() const
{
	if (M_Panels.IsValid())
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(this, "M_Panels", "GetIsValidPanels", this);
	return false;
}

float UElectricArmorComponent::TryDischargeAgainstHeat(const EArmorPlate PlateHit, const FVector& HitLocation)
{
	if (M_StoredCharges <= 0 || not GetIsValidTank() || not M_Tank->IsUnitAlive()
		|| not GetIsCoveredByLivePlates(PlateHit, HitLocation))
	{
		return ElectricArmorStatics::NoDischargeDamageMlt;
	}
	--M_StoredCharges;
	++M_DischargeCount;
	UWorld* World = GetWorld();
	if (IsValid(World) && not World->GetTimerManager().IsTimerActive(M_ChargeTimer))
	{
		World->GetTimerManager().SetTimer(
			M_ChargeTimer, this, &UElectricArmorComponent::RestoreCharge, M_SecondsPerCharge, true);
	}
	return M_HeatDamageMultiplier;
}

bool UElectricArmorComponent::GetIsCoveredByLivePlates(const EArmorPlate PlateHit, const FVector& HitLocation) const
{
	switch (PlateHit)
	{
	case EArmorPlate::Plate_SideLeft:
	case EArmorPlate::Plate_SideLowerLeft:
		return GetIsValidPanels() && M_Panels->GetHasIntactPanels(EAddOnArmorPanelSide::Left);
	case EArmorPlate::Plate_SideRight:
	case EArmorPlate::Plate_SideLowerRight:
		return GetIsValidPanels() && M_Panels->GetHasIntactPanels(EAddOnArmorPanelSide::Right);
	case EArmorPlate::Turret_SideLeft:
	case EArmorPlate::Turret_SideRight:
		return true;
	case EArmorPlate::Turret_SidesAndRear:
		break;
	default:
		return false;
	}
	// The copper plates of the turret are fixed on its two sides; its rear is bare.
	const TArray<ACPPTurretsMaster*> Turrets = M_Tank->GetTurrets();
	const ACPPTurretsMaster* const Turret = Turrets.IsEmpty() ? nullptr : Turrets[0];
	if (not IsValid(Turret))
	{
		return false;
	}
	const FVector LocalOffset = Turret->GetActorTransform().InverseTransformVectorNoScale(
		HitLocation - Turret->GetActorLocation()).GetSafeNormal2D();
	return FMath::Abs(LocalOffset.Y) >= ElectricArmorStatics::MinTurretSideSine;
}

void UElectricArmorComponent::RestoreCharge()
{
	M_StoredCharges = FMath::Min(M_StoredCharges + 1, M_MaxCharges);
	UWorld* World = GetWorld();
	if (M_StoredCharges >= M_MaxCharges && IsValid(World))
	{
		World->GetTimerManager().ClearTimer(M_ChargeTimer);
	}
}

void UElectricArmorComponent::ShockNearbyInfantry()
{
	if (M_StoredCharges <= 0 || not GetIsValidTank() || not M_Tank->IsUnitAlive())
	{
		return;
	}
	if (not M_Footprint.GetIsValid())
	{
		// The chassis has no bodies until it is set up; a later check measures again.
		M_Footprint = RTSVehicleFootprint::BuildFromChassisMesh(M_Tank->GetTankMesh());
	}
	const URTSComponent* const RTSComponent = M_Tank->GetRTSComponent();
	if (not M_Footprint.GetIsValid() || not IsValid(RTSComponent))
	{
		return;
	}
	// Killing a soldier removes him from the unit manager's arrays, so collect first.
	TArray<ASquadUnit*> Soldiers;
	CollectHostileSoldiersInReach(FRTSPlayers::GetHostileMask(RTSComponent->GetOwningPlayer()), Soldiers);
	const float Damage = M_ShockDamagePerSecond * M_ShockIntervalSeconds;
	for (ASquadUnit* const Soldier : Soldiers)
	{
		if (not IsValid(Soldier) || not Soldier->IsUnitAlive() || not UBehSquadElectroShocked::ShockSquadOf(*Soldier))
		{
			continue;
		}
		const FDamageEvent DamageEvent = FRTSWeaponHelpers::MakeBasicDamageEvent(ERTSDamageType::Kinetic);
		Soldier->TakeDamage(Damage, DamageEvent, M_Tank->GetInstigatorController(), M_Tank.Get());
	}
}

void UElectricArmorComponent::CollectHostileSoldiersInReach(const uint8 HostileMask,
                                                            TArray<ASquadUnit*>& OutSoldiers) const
{
	UGameUnitManager* const UnitManager = FRTS_Statics::GetGameUnitManager(this);
	const FVector2D Forward = FVector2D(M_Tank->GetActorForwardVector()).GetSafeNormal();
	if (HostileMask == 0 || not IsValid(UnitManager) || Forward.IsNearlyZero())
	{
		return;
	}
	const FVector2D HullCenter = M_Footprint.GetWorldCenter(FVector2D(M_Tank->GetActorLocation()), Forward);
	for (int32 Player = RTSPlayers::HumanPlayer; Player <= RTSPlayers::MaxPlayers; ++Player)
	{
		if (not FRTSPlayers::IsPlayerInMask(Player, HostileMask))
		{
			continue;
		}
		Algo::CopyIf(UnitManager->GetSquadUnitsOfPlayerView(static_cast<uint8>(Player)), OutSoldiers,
		             [this, &HullCenter, &Forward](ASquadUnit* const Soldier)
		             {
			             return IsValid(Soldier) && Soldier->IsUnitAlive()
				             && GetIsInReach(*Soldier, HullCenter, Forward);
		             });
	}
}

bool UElectricArmorComponent::GetIsInReach(const ASquadUnit& Soldier, const FVector2D& HullCenter,
                                           const FVector2D& Forward) const
{
	const FVector Location = Soldier.GetActorLocation();
	const FVector2D Right(-Forward.Y, Forward.X);
	const FVector2D Offset = FVector2D(Location) - HullCenter;
	return FMath::Abs(Location.Z - M_Tank->GetActorLocation().Z) <= ElectricArmorStatics::MaxHeightDifferenceCm
		&& FMath::Abs(FVector2D::DotProduct(Offset, Forward)) <= M_Footprint.HalfLength + M_ShockReachCm
		&& FMath::Abs(FVector2D::DotProduct(Offset, Right)) <= M_Footprint.HalfWidth + M_ShockReachCm;
}
