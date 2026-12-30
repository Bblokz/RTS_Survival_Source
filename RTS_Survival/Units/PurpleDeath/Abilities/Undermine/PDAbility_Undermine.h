// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Units/PurpleDeath/Abilities/Core/PDAbilityComponent.h"
#include "PDAbility_Undermine.generated.h"

class APDBurrower;
enum class EBuildingExpansionType : uint8;

/** The rules of Undermine that need no map, so that a test can run them. */
struct RTS_SURVIVAL_API FPDUndermineRules
{
	/**
	 * @param Type Of a standing building expansion.
	 * @param bHasWeapon Whether it carries a turret or weapon.
	 * @return Whether it is a weapon pit, bunker or other defence that stands on the ground.
	 */
	static bool GetIsDefensiveExpansion(const EBuildingExpansionType Type, const bool bHasWeapon);

	/** @return Damage of the eruption before the structure's armour takes its part. */
	static float GetDamage(const float MaxHealth);

	/** @return How long the soil works under the structure before the Burrower comes up. */
	static float GetTunnelSeconds();

	/** @return From the start of the rise until the damage lands. */
	static float GetStrikeDelaySeconds();

	/** @return From the start of the rise until it may dive again. */
	static float GetExposedSeconds();
};

/** Where one use of Undermine is. */
enum class EPDUndermineStage : uint8
{
	Idle,
	// On its way under the ground.
	Travels,
	// Beside the structure, still under it; the ground warns the defender.
	Tunnels,
	// Out of the ground, struck or about to, and it cannot dive.
	Exposed
};

/**
 * @brief Burrower: goes under the ground to a hostile pit, bunker or occupied building, erupts against it for heavy
 * damage and then stands out of the ground for a while, unable to dive or move.
 *
 * The way there is a normal attack order, so any other order given before the eruption cancels it.
 */
UCLASS()
class RTS_SURVIVAL_API UPDAbility_Undermine : public UPDAbilityComponent
{
	GENERATED_BODY()

public:
	virtual EPDAbility GetAbility() const override { return EPDAbility::Undermine; }
	virtual EPDAbilityTarget GetTargeting() const override { return EPDAbilityTarget::Actor; }
	virtual FText GetDisplayName() const override;
	virtual FText GetDescription() const override;
	virtual int32 GetCooldownSeconds() const override;
	virtual bool CanActivate(const FVector& Point, const AActor* Target) const override;

protected:
	virtual bool DoAbility(const FVector& Point, AActor* Target) override;
	virtual void OnDeactivated() override;

private:
	FTimerHandle M_StepTimer;
	TWeakObjectPtr<AActor> M_Target;
	// The attack order it travels with; another serial means the player gave a new order.
	uint64 M_OrderSerial = 0;
	float M_StageSeconds = 0.f;
	float M_SecondsToPuff = 0.f;
	EPDUndermineStage M_Stage = EPDUndermineStage::Idle;
	bool bM_HasLunged = false;
	bool bM_HasStruck = false;

	APDBurrower* GetBurrower() const;

	/**
	 * @param Clicked The structure or a part of it, such as its gun.
	 * @return The hostile defensive structure on the ground that was meant; null when there is none.
	 */
	AActor* FindStructure(AActor* Clicked) const;
	bool GetIsDefensiveStructure(const AActor& Actor) const;
	bool GetIsHeldByEnemy(const AActor& Structure) const;
	bool GetStandsOnGround(const AActor& Structure) const;
	bool GetIsOrderUnchanged() const;
	/** @return The point of the structure's box that is nearest to the Burrower, at the Burrower's height. */
	FVector GetNearEdge(const AActor& Structure) const;

	void Step();
	void StepTravels(APDBurrower& Burrower);
	void StepTunnels(APDBurrower& Burrower);
	void StepExposed(APDBurrower& Burrower);
	void StartTunnel(APDBurrower& Burrower);
	void StartExposed(APDBurrower& Burrower);
	void Lunge(APDBurrower& Burrower);
	void Strike(APDBurrower& Burrower);
	void Burst(const APDBurrower& Burrower, const FVector& Place, const float Scale) const;
};
