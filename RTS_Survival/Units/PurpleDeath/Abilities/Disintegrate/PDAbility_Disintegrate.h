// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Behaviours/Behaviour.h"
#include "RTS_Survival/Units/PurpleDeath/Abilities/Core/PDAbilityComponent.h"
#include "PDAbility_Disintegrate.generated.h"

class UMaterialInstanceDynamic;
class UResourceComponent;
enum class ERTSResourceType : uint8;

/** The rules of Disintegrate that need no map. */
namespace PDAbilityDisintegrateRules
{
	RTS_SURVIVAL_API int32 GetMetalCost();

	/** @return Whether a swarm may tear its plating out of this: metal, enough of it, and not plated yet. */
	RTS_SURVIVAL_API bool GetCanConsume(ERTSResourceType Type, int32 AmountLeft, bool bIsPlated);

	/**
	 * @brief Takes the metal out of the field the way a harvest does, so it breaks apart, empties and reaches guests as
	 * usual. Nothing goes to any player's stock.
	 * @return The amount taken, the full cost or 0.
	 */
	RTS_SURVIVAL_API int32 TakeMetal(UResourceComponent& Resource);

	/** @return The share of damage felt once plated, from the share felt before. */
	RTS_SURVIVAL_API float GetPlatedMultiplier(float Before);
	/** @return The inverse of GetPlatedMultiplier. */
	RTS_SURVIVAL_API float GetUnplatedMultiplier(float Plated);

	/** @return How near the swarm has to be to the middle of a field of this half width. */
	RTS_SURVIVAL_API float GetRangeCm(float FieldRadiusCm);
}

/**
 * @brief The metal a Rust Swarm has taken in: it feels less damage for the rest of its life and its cloud turns to
 * bright, tight steel. A second one is not added.
 * @note The look is applied to the material instances the cloud component made, also on a co-op guest.
 */
UCLASS()
class RTS_SURVIVAL_API UPDAbilityDisintegrateBehaviour : public UBehaviour
{
	GENERATED_BODY()

public:
	UPDAbilityDisintegrateBehaviour();

	virtual void NetCopy_Shown(AActor& Unit) override;
	virtual void NetCopy_Hidden() override;

protected:
	virtual void OnAdded(AActor* BehaviourOwner) override;
	virtual void OnRemoved(AActor* BehaviourOwner) override;

private:
	// What the cloud looked like before, to set back.
	struct FPlatedSkin
	{
		TWeakObjectPtr<UMaterialInstanceDynamic> Skin;
		FLinearColor Iron = FLinearColor::Black;
		FLinearColor Oil = FLinearColor::Black;
		FLinearColor Rust = FLinearColor::Black;
		float Swell = 0.f;
		float Buzz = 0.f;
	};

	TArray<FPlatedSkin> M_Skins;
	bool bM_IsReducingDamage = false;

	void ApplyLook(const AActor& Unit);
	void RemoveLook();
};

/**
 * @brief Rust Swarm, targeted on a metal field: it rips 250 metal out of it, pours over the field for a moment and
 * comes away plated (UPDAbilityDisintegrateBehaviour). Once per swarm.
 */
UCLASS()
class RTS_SURVIVAL_API UPDAbility_Disintegrate : public UPDAbilityComponent
{
	GENERATED_BODY()

public:
	virtual EPDAbility GetAbility() const override { return EPDAbility::Disintegrate; }
	virtual EPDAbilityTarget GetTargeting() const override { return EPDAbilityTarget::Actor; }
	virtual FText GetDisplayName() const override;
	virtual FText GetDescription() const override;
	// Being plated is what stops a second use.
	virtual int32 GetCooldownSeconds() const override { return 0; }
	virtual float GetRangeCm() const override;
	virtual bool CanActivate(const FVector& Point, const AActor* Target) const override;

	bool GetIsPlated() const;

protected:
	virtual bool DoAbility(const FVector& Point, AActor* Target) override;
	virtual void OnDeactivated() override;

private:
	// Half width of the field last asked about; GetRangeCm is not told the target.
	mutable float M_FieldRadiusCm = 0.f;

	// Runs while the swarm's bodies pour over the field. Look only, the metal is taken at once.
	FTimerHandle M_FeedTimer;
	FVector M_FeedPoint = FVector::ZeroVector;
	float M_FeedSecondsLeft = 0.f;

	void StartFeeding(const FVector& Point);
	void UpdateFeeding();
	void PlayIntakeEffects(const FVector& FieldPlace) const;
};
