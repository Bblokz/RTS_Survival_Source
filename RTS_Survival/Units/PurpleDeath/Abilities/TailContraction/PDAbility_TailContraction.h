// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Units/PurpleDeath/Abilities/Core/PDAbilityComponent.h"
#include "PDAbility_TailContraction.generated.h"

class APDLatcher;
class ATankMaster;
class UNiagaraSystem;
class USoundBase;

/** The rules of the Tail Contraction that need no map. */
namespace PDAbilityTailContractionRules
{
	/** @return Flat unit directions to try to throw it in: the preferred one first, then further and further round. */
	RTS_SURVIVAL_API TArray<FVector> GetThrowDirections(const FVector& Preferred);

	/**
	 * @param PreyRadius Circle round the hull of the vehicle that it sits on.
	 * @param OwnRadius Circle round its own hull.
	 * @return How far from the middle of the vehicle it is thrown: well clear of the two hulls.
	 */
	RTS_SURVIVAL_API float GetThrowDistanceCm(float PreyRadius, float OwnRadius);

	/** @return Damage of the punch, which asks no armour. */
	RTS_SURVIVAL_API float GetPunchDamage();
}

/**
 * @brief The Latcher's Tail Contraction: while it rides a vehicle it fires its tail through the roof in one heavy punch,
 * like a T4 bacteriophage, and is thrown off by it onto ground that it can walk.
 * @note Setup in Blueprint: nothing. For an effect or a sound of its own add a Blueprint child of this component to the
 * Latcher; the subsystem then uses that one.
 */
UCLASS(Blueprintable, ClassGroup = (RTS), meta = (BlueprintSpawnableComponent))
class RTS_SURVIVAL_API UPDAbility_TailContraction : public UPDAbilityComponent
{
	GENERATED_BODY()

public:
	virtual EPDAbility GetAbility() const override { return EPDAbility::TailContraction; }
	virtual FText GetDisplayName() const override;
	virtual FText GetDescription() const override;
	virtual int32 GetCooldownSeconds() const override;

	/** Only while it sits on a living vehicle. */
	virtual bool CanActivate(const FVector& Point, const AActor* Target) const override;

protected:
	virtual bool DoAbility(const FVector& Point, AActor* Target) override;

	// Where the tail goes into the roof. Without one the engine shows nothing.
	UPROPERTY(EditDefaultsOnly, Category = "Purple Death")
	TObjectPtr<UNiagaraSystem> PunchEffect;

	// Without one it plays the sound of its sting.
	UPROPERTY(EditDefaultsOnly, Category = "Purple Death")
	TObjectPtr<USoundBase> PunchSound;

	// Socket of the Latcher's mesh at the point of its sting; without it the effect is at the Latcher itself.
	UPROPERTY(EditDefaultsOnly, Category = "Purple Death")
	FName PunchSocket = TEXT("Sting");

private:
	APDLatcher* GetRidingLatcher() const;

	/**
	 * @brief Looks round the vehicle for walkable ground, free of hulls and connected to where the vehicle stands.
	 * @param OutPlace Receives where the actor belongs, at the height above the ground that the vehicle has.
	 * @return False when there is none; it then keeps the place where it gets off.
	 */
	bool FindLandingPlace(const APDLatcher& Latcher, const ATankMaster& Prey, FVector& OutPlace) const;

	void PlayPunch(const APDLatcher& Latcher) const;
};
