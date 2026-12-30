// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "PDAbilityTypes.h"
#include "PDAbilityComponent.generated.h"

class ICommands;

/**
 * @brief Base of every Purple Death ability. UPDAbilitySubsystem adds the right child to a unit at runtime and puts its
 * button on the command card, so no unit class or Blueprint has to know about abilities.
 *
 * A child answers what it is (GetAbility, GetTargeting, names, cooldown, range) and does the work in DoAbility. Register
 * it with one static FPDAbilityRegistrar in its own .cpp.
 *
 * The life of a use: TryUse checks the card, the cooldown and CanActivate, walks into range when the target is too far,
 * then calls DoAbility. The cooldown starts when DoAbility returns true. An ability that stays on (a toggle or a channel)
 * calls SetAbilityActive(true) and ends through Deactivate.
 *
 * @note Runs on the host and in single player only. A co-op guest gets no button yet.
 */
UCLASS(Abstract)
class RTS_SURVIVAL_API UPDAbilityComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UPDAbilityComponent();

	virtual EPDAbility GetAbility() const PURE_VIRTUAL(UPDAbilityComponent::GetAbility, return EPDAbility::None;);
	virtual EPDAbilityTarget GetTargeting() const { return EPDAbilityTarget::Instant; }
	virtual FText GetDisplayName() const { return FText::GetEmpty(); }
	virtual FText GetDescription() const { return FText::GetEmpty(); }
	virtual int32 GetCooldownSeconds() const { return 30; }

	/** @return Distance to the target from which the ability can be done; 0 means from anywhere. */
	virtual float GetRangeCm() const { return 0.f; }

	/**
	 * @brief Called before anything happens, also before walking into range.
	 * @param Point Clicked place; the owner's location for Instant and Toggle.
	 * @param Target Clicked actor, may be null.
	 * @return Whether this use makes sense now.
	 */
	virtual bool CanActivate(const FVector& Point, const AActor* Target) const { return true; }

	/**
	 * @brief The button was used. A toggle that is already on is deactivated; a targeted ability may walk first.
	 * @return Whether the use was accepted.
	 */
	bool TryUse(const FVector& Point, AActor* Target);

	/** Ends a running toggle or channel. Safe to call at any time. */
	void StopAbility();

	bool GetIsAbilityActive() const { return bM_IsActive; }

	/** @return Where to look for this ability on an actor; null when it has none of this kind. */
	static UPDAbilityComponent* FindOn(const AActor* Actor, EPDAbility Ability);

	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

protected:
	/**
	 * @brief Does the ability. The owner is in range.
	 * @return False when nothing happened, so no cooldown starts.
	 */
	virtual bool DoAbility(const FVector& Point, AActor* Target) PURE_VIRTUAL(UPDAbilityComponent::DoAbility, return false;);

	/** Cleanup of a toggle or channel; also called when the owner is removed. */
	virtual void OnDeactivated() {}

	void SetAbilityActive(const bool bIsNowOn) { bM_IsActive = bIsNowOn; }

	ICommands* GetOwnerCommands() const;

	/** @return The player that owns the unit, 0 when unknown. */
	uint8 GetOwnerPlayer() const;

private:
	bool GetIsReady() const;
	bool GetIsInRange(const FVector& Point, const AActor* Target) const;
	void StartApproach(const FVector& Point, AActor* Target);
	void UpdateApproach();
	void StopApproach();
	bool ActivateAndStartCooldown(const FVector& Point, AActor* Target);

	FTimerHandle M_ApproachTimer;
	TWeakObjectPtr<AActor> M_ApproachTarget;
	FVector M_ApproachPoint = FVector::ZeroVector;
	bool bM_ApproachHadTarget = false;
	bool bM_IsActive = false;
};
