// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Units/PurpleDeath/Abilities/Core/PDAbilityComponent.h"
#include "PDAbility_HotDrop.generated.h"

class APDCarrier;
class ASquadController;
class ASquadUnit;

/** One Crawler on its way down. */
struct FPDHotDropFall
{
	TWeakObjectPtr<ASquadUnit> Unit;
	FVector Start = FVector::ZeroVector;
	// Where its actor is once it stands.
	FVector End = FVector::ZeroVector;
	float Seconds = 0.f;
};

/**
 * @brief The Carrier's Hot Drop: it lets go of its pack while it flies on. The Crawlers fall to navigable ground under
 * their claws and arrive hurt. Where each lands is chosen before anyone is let go; without a place for every one of
 * them nothing happens. The squad takes orders during the fall, but carries them out once all of its Crawlers stand.
 */
UCLASS()
class RTS_SURVIVAL_API UPDAbility_HotDrop : public UPDAbilityComponent
{
	GENERATED_BODY()

public:
	UPDAbility_HotDrop();

	virtual EPDAbility GetAbility() const override { return EPDAbility::HotDrop; }
	virtual FText GetDisplayName() const override;
	virtual FText GetDescription() const override;
	virtual int32 GetCooldownSeconds() const override;
	virtual bool CanActivate(const FVector& Point, const AActor* Target) const override;

	virtual void TickComponent(float DeltaTime, ELevelTick TickType,
	                           FActorComponentTickFunction* ThisTickFunction) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/**
	 * @param NumCarried Crawlers that hang under the Carrier.
	 * @param bIsUnderway Whether it flies or still glides.
	 * @param HeightCm Its height above the landscape.
	 * @return Whether there is a pack to drop from the air; a Carrier that has landed drops it by its cargo order.
	 */
	static bool GetMayDrop(int32 NumCarried, bool bIsUnderway, float HeightCm);
	static float GetFallSeconds(float HeightCm);
	/** @return Place on the way down, level at a steady rate and ever faster downwards. @param Share 0 to 1. */
	static FVector GetFallPlace(const FVector& Start, const FVector& End, float Share);
	static float GetDamageOfLanding(float CurrentHealth);

	/**
	 * @brief Looks under its claw first, then under the Carrier, then ever further round the Carrier.
	 * @param Wanted Where it would land by its fall alone.
	 * @param Centre Under the Carrier, at the same height.
	 * @param Project Gives the navigable ground at a place, false when there is none.
	 * @return False when there is no navigable ground near enough.
	 */
	static bool FindLandingPlace(const FVector& Wanted, const FVector& Centre,
	                             TFunctionRef<bool(const FVector&, FVector&)> Project, FVector& OutPlace);

protected:
	virtual bool DoAbility(const FVector& Point, AActor* Target) override;
	virtual void OnDeactivated() override;

private:
	TArray<FPDHotDropFall> M_Falls;
	// Squads whose orders wait for the landing.
	TArray<TWeakObjectPtr<ASquadController>> M_HeldSquads;
	float M_SecondsFalling = 0.f;

	/** @return Height of the landscape at a place; false on maps without one. */
	bool GetGroundHeight(const FVector& Place, float& OutHeight) const;
	/** @return Navigable ground for this Crawler near a place under the Carrier. */
	bool FindLandingFor(const APDCarrier& Carrier, ASquadUnit& Unit, const FVector& Start, FPDHotDropFall& OutFall) const;
	/** @return False when a Crawler of the pack has nowhere to land. */
	bool PlanFalls(const APDCarrier& Carrier, TArray<ASquadController*>& OutSquads,
	               TArray<FPDHotDropFall>& OutFalls) const;
	/** Takes the squad out of the Carrier and holds its orders. @return False when it could not leave. */
	bool ReleaseSquad(ASquadController& Squad);
	void StartFall(const FPDHotDropFall& Fall) const;
	/** Stands the Crawler on its place and hurts it. */
	void Land(const FPDHotDropFall& Fall) const;
	void ReleaseHolds();
};
