// AssaultTank.h
// Copyright (C) 2020-2025 Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Units/Tanks/TrackedTank/TrackedTankMaster.h"
#include "RTS_Survival/Weapons/Turret/Embedded/EmbededTurretInterface.h"
#include "AssaultTank.generated.h"

class UBowGateComponent;
class URaisedGunMountComponent;

UCLASS()
class AAssaultTank : public ATrackedTankMaster, public IEmbeddedTurretInterface
{
	GENERATED_BODY()

public:
	// Sets default values for this pawn's properties
	AAssaultTank(const FObjectInitializer& ObjectInitializer);

	virtual bool TurnBase_Implementation(const float Degrees) override;

	virtual float GetCurrentTurretAngle_Implementation() const override;
    virtual void SetTurretAngle_Implementation(const float NewAngle) override;
    virtual void UpdateTargetPitch_Implementation(const float NewPitch) override;
    virtual void PlaySingleFireAnimation_Implementation(int32 WeaponIndex) override;
    virtual void PlayBurstFireAnimation_Implementation(int32 WeaponIndex) override;

	/** @param NewRaisedGunMount The mount that lifts this vehicle's gun; it registers itself when it begins play. */
	void SetRaisedGunMount(URaisedGunMountComponent* NewRaisedGunMount);

	/** @param bAnchored Whether the raised gun holds the hull in place; a dug-in hull stays held either way. */
	void SetHullAnchoredByGunMount(const bool bAnchored);

	/** @param NewBowGate The armour plate over this vehicle's bow; it registers itself when it begins play. */
	void SetBowGate(UBowGateComponent* NewBowGate);

	/** @param bIsReserved True while an ability points the hull; a gun may then not turn it to its own target. */
	void SetIsHullTurnReserved(const bool bIsReserved) { bM_IsHullTurnReserved = bIsReserved; }

protected:
	virtual void ExecuteMoveCommand(const FVector MoveToLocation) override;
	virtual void ExecuteReverseCommand(const FVector ReverseToLocation) override;
	virtual void ExecuteRotateTowardsCommand(const FRotator RotateToRotator, const bool IsQueueCommand) override;
	virtual bool GetIsAnchoredInPlace() const override;

	// Called when the game starts or when spawned
	virtual void BeginPlay() override;

	// Dig-in unit interface overrides so we can lock/unlock hull rotation.
	virtual void OnStartDigIn() override;
	virtual void OnBreakCoverCompleted() override;

private:
	// When true, embedded assault turrets are not allowed to rotate the hull.
	bool bM_IsHullRotationLocked = false;
	// See SetIsHullTurnReserved.
	bool bM_IsHullTurnReserved = false;

	void LockHullRotation();
	void UnlockHullRotation();

	// Optional: only assault guns with a lifted gun (the SU-76 Stork) have one, so unset is no error.
	UPROPERTY()
	TWeakObjectPtr<URaisedGunMountComponent> M_RaisedGunMount;

	/** @return Whether an order that drives or turns the hull has to wait until the gun is down. */
	bool GetMustLowerGunFirst() const;
	bool GetIsGunMountUp() const;

	// Optional: only assault guns with a folding bow plate have one, so unset is no error.
	UPROPERTY()
	TWeakObjectPtr<UBowGateComponent> M_BowGate;

	/** @return Whether an order that drives the hull has to wait until the bow plate is down. */
	bool GetMustLowerBowGateFirst() const;
};
