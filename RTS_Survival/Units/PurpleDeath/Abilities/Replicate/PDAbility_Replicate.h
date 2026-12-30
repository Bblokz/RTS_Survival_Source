// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Units/PurpleDeath/Abilities/Core/PDAbilityComponent.h"
#include "PDAbility_Replicate.generated.h"

class APDSwarm;
class UNiagaraSystem;
class USoundBase;

/** What a bite killed, as far as the charge cares. */
enum class EPDReplicateVictim : uint8
{
	Nothing,
	Soldier,
	Vehicle,
	Structure
};

/**
 * @brief Purple Swarm: what it kills charges it. When full, the button splits off a small swarm that fights on its own
 * for a short time, as a virus copies itself. The copy has no charge and cannot split.
 * @note Needs APDSwarm::OnBiteKilled, APDSwarm::SetBiteShare, SetBiteReachShare and UPDCloudComponent::SetBodyShare.
 */
UCLASS()
class RTS_SURVIVAL_API UPDAbility_Replicate : public UPDAbilityComponent
{
	GENERATED_BODY()

public:
	UPDAbility_Replicate();

	virtual EPDAbility GetAbility() const override { return EPDAbility::Replicate; }
	virtual FText GetDisplayName() const override;
	/** Also tells how full the charge is; there is no other place to show it yet. */
	virtual FText GetDescription() const override;
	virtual int32 GetCooldownSeconds() const override;
	virtual bool CanActivate(const FVector& Point, const AActor* Target) const override;

	int32 GetCharge() const { return M_Charge; }

	static int32 GetChargeNeeded();
	/** @return The charge after this kill; it never goes over full. */
	static int32 AddCharge(int32 Charge, EPDReplicateVictim Victim);
	static bool GetIsFull(int32 Charge);
	/** By its kind only; whether it was a copy is asked before. */
	static EPDReplicateVictim GetVictimKind(const AActor& Victim);
	/** @return Whether this is a short-lived creature, which gets no charge and gives none. */
	static bool GetIsCopy(const AActor& Actor);
	static bool GetIsCopyFrom(float LifeSpanLeft, bool bHasCopyTag);
	/** @return Actor tag of every small swarm; Settle uses the same. */
	static FName GetCopyTag();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

protected:
	virtual bool DoAbility(const FVector& Point, AActor* Target) override;

private:
	/** @param VictimLifeSpan Read before the hit, as is the player: death may change both. */
	void OnBiteKilled(const AActor& Victim, int32 VictimPlayer, float VictimLifeSpan);
	/** @return Beside the parent on ground that can be walked, else the parent's own place. */
	FVector FindSplitPlace(const APDSwarm& Parent) const;
	/** Makes the new swarm a lesser one: fewer bodies, less health, a smaller and weaker bite. */
	void WeakenCopy(APDSwarm& Copy) const;
	/** Lets the copy thin out and die at the end of its time, instead of vanishing. */
	void DissolveLater(APDSwarm& Copy) const;
	void PlaySplit(const FVector& Place) const;

	// Optional art; the ability works without it.
	UPROPERTY()
	TSoftObjectPtr<UNiagaraSystem> M_SplitEffect;

	UPROPERTY()
	TSoftObjectPtr<USoundBase> M_SplitSound;

	FDelegateHandle M_KillHandle;
	int32 M_Charge = 0;
};
