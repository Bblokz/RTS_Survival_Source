// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Units/PurpleDeath/Abilities/Core/PDAbilityComponent.h"
#include "PDAbility_Ambush.generated.h"

class APDCrawlerSquad;
class ASquadUnit;
class UNiagaraSystem;
class USkeletalMeshComponent;
class USoundBase;
class UStaticMesh;
class UStaticMeshComponent;
enum class ERTSAggroBehaviour : uint8;

/** Where a pack in Ambush mode is. It stays in the mode until the button or another order ends it. */
enum class EPDCrawlerAmbushState : uint8
{
	// Folding up; still in plain sight.
	Folding,
	// Hidden from hostiles.
	Dormant,
	// Broke cover and fights; folds again when it has been calm long enough.
	Sprung
};

/** What the pack does next, see UPDAbility_CrawlerAmbush::DecideStep. */
enum class EPDCrawlerAmbushStep : uint8
{
	Stay,
	Hide,
	// Breaks cover with nobody to go for: something hurt it.
	Reveal,
	// Breaks cover, if it has not, and goes for the nearest prey.
	Attack,
	Fold,
	End
};

/** What the pack knows of itself and around it at one check. */
struct FPDCrawlerAmbushSense
{
	// Flat distance from the nearest Crawler to the nearest hostile soldier or vehicle its side sees.
	float NearestPreyCm = TNumericLimits<float>::Max();
	float SecondsFolding = 0.f;
	// Since a hostile was last close or the pack was last hurt.
	float SecondsCalm = 0.f;
	// The running command is the attack the pack gave itself.
	bool bIsAttacking = false;
	// Somebody else gave it a command: a move, an attack on something else, boarding.
	bool bHasOtherOrder = false;
	bool bIsCarried = false;
	bool bWasHurt = false;
};

/** The distances and times DecideStep goes by. */
struct FPDCrawlerAmbushRules
{
	float SpringRadiusCm = 0.f;
	float CalmRadiusCm = 0.f;
	float FoldSeconds = 0.f;
	float CalmSeconds = 0.f;
};

/**
 * @brief Crawler pack: folds up and lies hidden, breaks cover on the first hostile that comes close, fights, and folds
 * again when it is calm. Not the merge gift "Ambush".
 * @note Hiding is UFowComp::SetHiddenFromHostilesUntil, renewed while dormant, as the Spore Fog does it.
 */
UCLASS()
class RTS_SURVIVAL_API UPDAbility_CrawlerAmbush : public UPDAbilityComponent
{
	GENERATED_BODY()

public:
	virtual EPDAbility GetAbility() const override { return EPDAbility::CrawlerAmbush; }
	virtual EPDAbilityTarget GetTargeting() const override { return EPDAbilityTarget::Toggle; }
	virtual FText GetDisplayName() const override;
	virtual FText GetDescription() const override;
	virtual int32 GetCooldownSeconds() const override;
	virtual bool CanActivate(const FVector& Point, const AActor* Target) const override;

	static FPDCrawlerAmbushRules GetRules();

	/** @return What a pack in this state does with what it knows. */
	static EPDCrawlerAmbushStep DecideStep(EPDCrawlerAmbushState State, const FPDCrawlerAmbushSense& Sense,
	                                       const FPDCrawlerAmbushRules& Rules);

protected:
	virtual bool DoAbility(const FVector& Point, AActor* Target) override;
	virtual void OnDeactivated() override;

private:
	// A Crawler's own mesh while the optional boil stands in for it.
	struct FBoil
	{
		TWeakObjectPtr<USkeletalMeshComponent> Body;
		TWeakObjectPtr<UStaticMeshComponent> Boil;
	};

	// Optional art; the ability does its work without any of it.
	UPROPERTY(Transient)
	TObjectPtr<UStaticMesh> M_BoilMesh;

	UPROPERTY(Transient)
	TObjectPtr<UNiagaraSystem> M_BurstEffect;

	UPROPERTY(Transient)
	TObjectPtr<USoundBase> M_SpringSound;

	TArray<FBoil> M_Boils;
	FTimerHandle M_Timer;
	EPDCrawlerAmbushState M_State = EPDCrawlerAmbushState::Folding;
	double M_FoldStartTime = 0.0;
	double M_LastDangerTime = 0.0;
	// Of all Crawlers together at the last check.
	float M_LastHealth = 0.f;
	// Restored when the mode ends; the value of Stance_None until it was read.
	ERTSAggroBehaviour M_StanceBefore{};
	// Only reveal what this ability hid, so a Spore Fog over the pack keeps its own hiding.
	bool bM_IsHiding = false;
	TWeakObjectPtr<AActor> M_OwnAttackTarget;

	// The search for prey answers a little later; answers of an older search are dropped.
	uint32 M_Sweep = 0;
	TWeakObjectPtr<AActor> M_SweepPrey;
	float M_SweepPreyCm = TNumericLimits<float>::Max();

	APDCrawlerSquad* GetSquad() const;

	void UpdateAmbush();
	FPDCrawlerAmbushSense MakeSense(APDCrawlerSquad& Squad, const TArray<ASquadUnit*>& Crawlers, double Now);
	void LookForPrey(const TArray<ASquadUnit*>& Crawlers);
	void NoticeHostile(AActor& Hostile);

	void FoldUp(const TArray<ASquadUnit*>& Crawlers);
	void HidePack(const TArray<ASquadUnit*>& Crawlers);
	void RenewHiding(APDCrawlerSquad& Squad, const TArray<ASquadUnit*>& Crawlers);
	void RevealPack(APDCrawlerSquad& Squad, const TArray<ASquadUnit*>& Crawlers);
	void Spring(APDCrawlerSquad& Squad, const TArray<ASquadUnit*>& Crawlers, AActor* Prey);
	void PlaySpringArt(const TArray<ASquadUnit*>& Crawlers, const AActor* Prey) const;

	void ShowBoils(const TArray<ASquadUnit*>& Crawlers);
	void RemoveBoils();

	void LoadOptionalArt();
};
