// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "PDWorm.h"
#include "PDLasher.generated.h"

class ATankMaster;
class UWeaponState;

/** What the Lasher and its prey are doing; the host decides, guests follow the attachment of the unit. */
enum class EPDLasherHold : uint8
{
	Free,
	// Winds itself round the vehicle; that already holds it.
	Coiling,
	Coiled
};

/**
 * @brief The Lasher: winds itself round a hostile vehicle, holds it still and stabs its roof. The vehicle cannot shoot either.
 * Others can shoot it meanwhile; it lets go when it gets another order and when either of them dies. Soldiers, buildings
 * and a vehicle that already carries a creature it stabs from the ground.
 * @note Setup in Blueprint: as APDWorm, anim class UPDWormSnakeAnimInstance.
 */
UCLASS()
class RTS_SURVIVAL_API APDLasher : public APDWorm
{
	GENERATED_BODY()

public:
	APDLasher(const FObjectInitializer& ObjectInitializer);

	virtual void Tick(float DeltaSeconds) override;

	EPDLasherHold GetHold() const { return M_Hold; }
	/** @return The vehicle it holds; null when it is free. */
	ATankMaster* GetPrey() const { return M_Prey.Get(); }

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual FPDHull GetHull() const override;
	virtual FPDWormBite GetBiteNumbers() const override;
	virtual float GetHuntRange() const override;
	virtual void UnitDies(const ERTSDeathType DeathType) override;
	virtual void OnBiteStrikes(const FVector& WorldTarget) override;
	virtual void OnCommandExecutionStarting(EAbilityID AbilityStarting) override;

private:
	EPDLasherHold M_Hold = EPDLasherHold::Free;

	UPROPERTY()
	TWeakObjectPtr<ATankMaster> M_Prey;

	UPROPERTY()
	TArray<TWeakObjectPtr<UWeaponState>> M_HeldWeapons;

	// Where the unit has its place on the vehicle, in the space of the vehicle, and where it started from.
	FTransform M_PlaceOnPrey = FTransform::Identity;
	FTransform M_PlaceBefore = FTransform::Identity;
	float M_SecondsInHold = 0.f;
	// A body that is not posed never stabs: after this time the roof is hurt all the same.
	float M_SecondsToStabAnyway = 0.f;
	bool bM_StyletIsIn = false;
	// Below 0 it may coil; after letting go or a vehicle without a hold it waits.
	float M_SecondsToCoil = 0.f;
	float M_SecondsToCheck = 0.f;

	bool GetIsPrey(AActor& Target) const;
	bool GetIsPreyAlive() const;

	void TickFree();
	void StartHold(ATankMaster& Prey);
	void TickHolding(float DeltaSeconds);
	/** @brief The coils lie round the turret and over the hatches: what is held cannot shoot either. */
	void HoldPreyWeapons(ATankMaster& Prey);
	void ReleasePrey();
	/** @brief The roof is hurt at the moment the stylet goes in, so that the player sees what hurts it. */
	void UpdateStab(float DeltaSeconds);
	void StabRoof();
	void LetGo(bool bDead);

	/** Guest: the body follows the attachment that the host sends. */
	void TickGuest();
};
