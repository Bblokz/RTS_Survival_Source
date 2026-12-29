// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailRepairHold.h"

// The weapon headers are not self-contained: these engine types must come first.
#include "GameFramework/DamageType.h"
#include "Sound/SoundBase.h"
#include "TimerManager.h"

#include "Components/SkeletalMeshComponent.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/RTSComponents/NavCollision/RTSNavCollision.h"
#include "RTS_Survival/Units/Tanks/TrackedTank/TrackedAnimationInstance.h"
#include "RTS_Survival/Units/Tanks/TrackedTank/TrackedTankMaster.h"
#include "RTS_Survival/Weapons/Turret/CPPTurretsMaster.h"

namespace ShieldRailRepairHoldPrivate
{
	constexpr double QuietSeconds = 0.25;
	constexpr float TurretDegreesPerSecond = 60.f;
}

bool FShieldRailRepairHold::Take(ATrackedTankMaster& Vehicle, UObject& Source, const FShieldRailRepairHull& Hull)
{
	const USkeletalMeshComponent* Chassis = Vehicle.GetTankMesh();
	UCommandData* Commands = Vehicle.GetIsValidCommandData();
	if (bM_IsHolding || not IsValid(Chassis) || not Chassis->IsSimulatingPhysics() || not IsValid(Commands))
	{
		return false;
	}
	M_Vehicle = &Vehicle;
	M_Source = &Source;
	M_Hull = Hull;
	bM_IsHolding = true;
	Commands->BeginCommandExecutionHold(&Source);
	Vehicle.BridgeLayer_SetAnchored(true);
	for (ACPPTurretsMaster* Turret : Vehicle.GetTurrets())
	{
		if (IsValid(Turret) && Turret->IsActorTickEnabled())
		{
			Turret->SetActorTickEnabled(false);
			M_Turrets.Add(Turret);
		}
	}
	KeepQuiet(Vehicle);
	return true;
}

void FShieldRailRepairHold::Release(const FTransform& Transform)
{
	if (not bM_IsHolding)
	{
		return;
	}
	ATrackedTankMaster* Vehicle = M_Vehicle.Get();
	const TWeakObjectPtr<UObject> Source = M_Source;
	const bool bIsAlive = IsValid(Vehicle) && Vehicle->IsUnitAlive();
	if (bIsAlive)
	{
		Place(Transform);
		ShowDriving(0.0);
	}
	bM_IsHolding = false;
	WakeTurrets();
	M_Vehicle.Reset();
	M_Source.Reset();
	if (not bIsAlive)
	{
		return;
	}
	Vehicle->BridgeLayer_SetAnchored(false);
	SetNavigationObstacle(*Vehicle, true);
	Vehicle->EnableWeaponsAfterAircraftDrop();
	// Last, because the order that waited starts here.
	if (UCommandData* Commands = Vehicle->GetIsValidCommandData())
	{
		Commands->EndCommandExecutionHold(Source.Get());
	}
}

void FShieldRailRepairHold::LetDie(const FTransform& Transform)
{
	if (not bM_IsHolding)
	{
		return;
	}
	Place(Transform);
	bM_IsHolding = false;
	M_Turrets.Reset();
	M_Vehicle.Reset();
	M_Source.Reset();
}

void FShieldRailRepairHold::Tick(const float DeltaSeconds)
{
	ATrackedTankMaster* Vehicle = M_Vehicle.Get();
	if (not bM_IsHolding || not IsValid(Vehicle))
	{
		return;
	}
	for (const TWeakObjectPtr<ACPPTurretsMaster>& Turret : M_Turrets)
	{
		USceneComponent* Root = Turret.IsValid() ? Turret->GetRootComponent() : nullptr;
		if (not IsValid(Root))
		{
			continue;
		}
		FRotator Rotation = Root->GetRelativeRotation();
		Rotation.Yaw = FMath::FixedTurn(
			Rotation.Yaw, 0.0, ShieldRailRepairHoldPrivate::TurretDegreesPerSecond * DeltaSeconds);
		Root->SetRelativeRotation(Rotation);
	}
	M_QuietAgain -= DeltaSeconds;
	if (M_QuietAgain <= 0.0)
	{
		M_QuietAgain = ShieldRailRepairHoldPrivate::QuietSeconds;
		KeepQuiet(*Vehicle);
	}
}

void FShieldRailRepairHold::KeepQuiet(ATrackedTankMaster& Vehicle) const
{
	Vehicle.SetTurretsDisabled();
	SetNavigationObstacle(Vehicle, false);
	const USkeletalMeshComponent* Chassis = Vehicle.GetTankMesh();
	if (IsValid(Chassis) && Chassis->IsSimulatingPhysics())
	{
		Vehicle.BridgeLayer_SetAnchored(true);
	}
}

void FShieldRailRepairHold::Place(const FTransform& Transform) const
{
	if (ATrackedTankMaster* Vehicle = M_Vehicle.Get())
	{
		Vehicle->SetActorLocationAndRotation(
			Transform.GetLocation(), Transform.GetRotation(), false, nullptr, ETeleportType::TeleportPhysics);
	}
}

void FShieldRailRepairHold::ShowDriving(const double Speed) const
{
	const ATrackedTankMaster* Vehicle = M_Vehicle.Get();
	const USkeletalMeshComponent* Chassis = IsValid(Vehicle) ? Vehicle->GetTankMesh() : nullptr;
	UChassisAnimInstance* Animation =
		IsValid(Chassis) ? Cast<UChassisAnimInstance>(Chassis->GetAnimInstance()) : nullptr;
	if (not IsValid(Animation))
	{
		return;
	}
	if (FMath::IsNearlyZero(Speed))
	{
		Animation->SetChassisAnimToIdle();
		return;
	}
	Animation->SetMovementParameters(FMath::Abs(Speed), 0.f, Speed > 0.0);
}

void FShieldRailRepairHold::WakeTurrets()
{
	for (const TWeakObjectPtr<ACPPTurretsMaster>& Turret : M_Turrets)
	{
		if (Turret.IsValid())
		{
			Turret->SetActorTickEnabled(true);
		}
	}
	M_Turrets.Reset();
}

void FShieldRailRepairHold::SetNavigationObstacle(const ATrackedTankMaster& Vehicle, const bool bIsObstacle) const
{
	if (URTSNavCollision* Obstacle = Vehicle.FindComponentByClass<URTSNavCollision>())
	{
		Obstacle->EnableAffectNavmesh(bIsObstacle);
	}
}
