// Copyright (C) 2020-2025 Bas Blokzijl - All rights reserved.


#include "AssaultTank.h"

#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/ModeAbilityComponent/RaisedGunMount/RaisedGunMountComponent.h"
#include "RTS_Survival/Units/Tanks/BowGate/BowGateComponent.h"


// Sets default values
AAssaultTank::AAssaultTank(const FObjectInitializer& ObjectInitializer)
	: ATrackedTankMaster(ObjectInitializer)
{
	// Set this pawn to call Tick() every frame.  You can turn this off to improve performance if you don't need it.
	PrimaryActorTick.bCanEverTick = true;
}

bool AAssaultTank::TurnBase_Implementation(const float Degrees)
{
	// 1) While dug in / digging in we do not allow hull rotation at all.
	if (bM_IsHullRotationLocked || bM_IsHullTurnReserved)
	{
		return false;
	}
	if (GetIsGunMountUp())
	{
		// The hull is anchored; the platform under the gun turns instead.
		return M_RaisedGunMount->TurnPlatform(Degrees);
	}

	// 2) Preserve original movement gate.
	const EAbilityID CurrentAbility = GetActiveCommandID();
	if (CurrentAbility == EAbilityID::IdMove
		|| CurrentAbility == EAbilityID::IdPatrol
		|| CurrentAbility == EAbilityID::IdReverseMove)
	{
		// Stop rotation from possible previous turn base command, as now the vehicle is moving.
		StopRotating();
		return false;
	}

	if (FoldPartsInBeforeMovement(false))
	{
		// Not taken, so the turret asks again until the parts are in.
		return false;
	}

	// 3) Regular base turn.
	FRotator TankRotation = GetActorRotation();
	TankRotation.Yaw += Degrees;
	ExecuteRotateTowardsCommand(TankRotation, false);
	return true;
}

float AAssaultTank::GetCurrentTurretAngle_Implementation() const
{
    return 0.0f;
}

void AAssaultTank::SetTurretAngle_Implementation(const float NewAngle)
{
    (void)NewAngle;
}

void AAssaultTank::UpdateTargetPitch_Implementation(const float NewPitch)
{
    (void)NewPitch;
}

void AAssaultTank::PlaySingleFireAnimation_Implementation(const int32 WeaponIndex)
{
    (void)WeaponIndex;
}

void AAssaultTank::PlayBurstFireAnimation_Implementation(const int32 WeaponIndex)
{
    (void)WeaponIndex;
}


// Called when the game starts or when spawned
void AAssaultTank::BeginPlay()
{
	Super::BeginPlay();
	
}


void AAssaultTank::OnStartDigIn()
{
	// Swap abilities / disable move & rotate as in base class.
	Super::OnStartDigIn();

	// As soon as we start digging in, freeze hull rotation for the embedded assault turret.
	LockHullRotation();
}

void AAssaultTank::OnBreakCoverCompleted()
{
	// Any way the dig-in ended (cancelled, wall destroyed or via break-cover command),
	// we allow the hull to rotate again.
	UnlockHullRotation();

	Super::OnBreakCoverCompleted();
}

void AAssaultTank::SetRaisedGunMount(URaisedGunMountComponent* NewRaisedGunMount)
{
	M_RaisedGunMount = NewRaisedGunMount;
}

void AAssaultTank::SetHullAnchoredByGunMount(const bool bAnchored)
{
	if (bAnchored)
	{
		StopRotating();
	}
	else if (Super::GetIsAnchoredInPlace())
	{
		return;
	}
	SetChassisAnchored(bAnchored);
}

bool AAssaultTank::GetIsGunMountUp() const
{
	return M_RaisedGunMount.IsValid() && not M_RaisedGunMount->GetIsStowed();
}

bool AAssaultTank::GetIsAnchoredInPlace() const
{
	return Super::GetIsAnchoredInPlace() || GetIsGunMountUp();
}

bool AAssaultTank::GetMustLowerGunFirst() const
{
	return M_RaisedGunMount.IsValid() && M_RaisedGunMount->LowerBeforeHullMoves();
}

void AAssaultTank::SetBowGate(UBowGateComponent* NewBowGate)
{
	M_BowGate = NewBowGate;
}

bool AAssaultTank::GetMustLowerBowGateFirst() const
{
	return M_BowGate.IsValid() && M_BowGate->LowerBeforeHullDrives();
}

void AAssaultTank::ExecuteMoveCommand(const FVector MoveToLocation)
{
	if (GetMustLowerGunFirst() || GetMustLowerBowGateFirst())
	{
		return;
	}
	Super::ExecuteMoveCommand(MoveToLocation);
}

void AAssaultTank::ExecuteReverseCommand(const FVector ReverseToLocation)
{
	if (GetMustLowerGunFirst() || GetMustLowerBowGateFirst())
	{
		return;
	}
	Super::ExecuteReverseCommand(ReverseToLocation);
}

void AAssaultTank::ExecuteRotateTowardsCommand(const FRotator RotateToRotator, const bool IsQueueCommand)
{
	// Only an order can wait; a turn that no order asked for is dropped while the hull is anchored.
	if (GetIsGunMountUp() && (not IsQueueCommand || GetMustLowerGunFirst()))
	{
		return;
	}
	Super::ExecuteRotateTowardsCommand(RotateToRotator, IsQueueCommand);
}

void AAssaultTank::LockHullRotation()
{
	if (bM_IsHullRotationLocked)
	{
		return;
	}

	bM_IsHullRotationLocked = true;

	// Ensure any in-flight rotate command is stopped so the hull stays fixed.
	StopRotating();
}

void AAssaultTank::UnlockHullRotation()
{
	bM_IsHullRotationLocked = false;
}