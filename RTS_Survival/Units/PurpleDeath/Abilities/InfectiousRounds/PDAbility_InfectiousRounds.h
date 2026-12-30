// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Units/PurpleDeath/Abilities/Core/PDAbilityComponent.h"
#include "PDAbility_InfectiousRounds.generated.h"

class ASquadController;
class ASquadUnit;
class UNiagaraSystem;
class USoundBase;

/** What is known of a body the squad shot, at the moment it was shot. */
struct FPDInfectiousVictim
{
	bool bIsSoldier = false;
	bool bIsDead = false;
	// False for Crawlers, husks and whatever else only walks on soldier code.
	bool bIsHuman = false;
	bool bIsOfGrowth = false;
	bool bIsHostile = false;
	// Brought up by an ability for a short time.
	bool bIsShortLived = false;
	// Bailed out of a destroyed vehicle.
	bool bIsEscapedCrew = false;
	bool bIsInsideVehicle = false;
};

/** A body that is about to get up. Its place in the squad is taken from this moment. */
struct FPDInfectiousRise
{
	TWeakObjectPtr<ASquadUnit> Body;
	TWeakObjectPtr<UClass> HuskClass;
	// Where he stood when he was shot, at the middle of his capsule.
	FVector Place = FVector::ZeroVector;
	float Yaw = 0.f;
	int32 Id = 0;
	FTimerHandle Timer;
};

/**
 * @brief Husk Squad: for a short time after the press, an enemy soldier that the squad's fire kills gets up as a husk
 * and takes the place of a lost one. The squad never grows past its full size.
 * @note Needs ASquadController::OnSquadWeaponKill and AddJoiningSquadUnit, and
 * USquadReinforcementComponent::GetUnpaidMissingUnitClasses.
 */
UCLASS()
class RTS_SURVIVAL_API UPDAbility_InfectiousRounds : public UPDAbilityComponent
{
	GENERATED_BODY()

public:
	UPDAbility_InfectiousRounds();

	virtual EPDAbility GetAbility() const override { return EPDAbility::InfectiousRounds; }
	virtual FText GetDisplayName() const override;
	virtual FText GetDescription() const override;
	virtual int32 GetCooldownSeconds() const override;
	virtual bool CanActivate(const FVector& Point, const AActor* Target) const override;

	static float GetWindowSeconds();
	static float GetRiseDelaySeconds();

	/** @return Whether this body is real enemy infantry, the only kind that gets up. */
	static bool GetCanRise(const FPDInfectiousVictim& Victim);

	/**
	 * @brief Picks who the next body becomes, so it fills a place that is really empty.
	 * @param Open Soldier classes the squad misses and has not paid to reinforce.
	 * @param Taken Classes of the bodies that are already getting up; each takes one place.
	 * @param HuskBase Only classes of this kind are raised.
	 * @return Null when no place is left.
	 */
	static UClass* ChooseRisingClass(TArray<UClass*> Open, TConstArrayView<UClass*> Taken, const UClass* HuskBase);

	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

protected:
	virtual bool DoAbility(const FVector& Point, AActor* Target) override;
	virtual void OnDeactivated() override;

private:
	ASquadController* GetSquad() const;
	void OnSquadKilled(AActor* KilledActor);
	FPDInfectiousVictim ReadVictim(ASquadUnit& Victim) const;
	/** @return The class of the next husk to rise; null when the squad has no place for one. */
	UClass* FindClassToRaise(const ASquadController& Squad) const;
	void Rise(int32 RiseId);
	/** @return The husk, standing where the body fell, already part of the squad. */
	ASquadUnit* SpawnHusk(ASquadController& Squad, const FPDInfectiousRise& Rising, UClass& HuskClass) const;
	/** @return On walkable ground, at the height a standing soldier has there. */
	FVector FindRisePlace(const FVector& Fallen, const UClass& HuskClass) const;
	void PlayRise(const FVector& Place) const;

	// Optional art; the ability works without it.
	UPROPERTY()
	TSoftObjectPtr<UNiagaraSystem> M_RiseEffect;

	UPROPERTY()
	TSoftObjectPtr<USoundBase> M_RiseSound;

	TArray<FPDInfectiousRise> M_Rising;
	// Several soldiers can report the same body.
	TSet<TWeakObjectPtr<const AActor>> M_ClaimedBodies;
	FDelegateHandle M_KillHandle;
	FTimerHandle M_WindowTimer;
	int32 M_NextRiseId = 0;
};
