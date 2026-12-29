// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "PDCrawler.generated.h"

/**
 * @brief One Crawler of a pack: a squad unit that runs up to its prey on its own instead of in formation. It takes no
 * cover, does not lie down, bleeds and screams like no human and leaves no soldier's corpse.
 * @note Setup in Blueprint: mesh, anim class (UPDSquadLegsAnimInstance), Weapon = a child of APDStingWeapon.
 */
UCLASS()
class RTS_SURVIVAL_API APDCrawler : public ASquadUnit
{
	GENERATED_BODY()

public:
	APDCrawler(const FObjectInitializer& ObjectInitializer);

	virtual bool GetIsHumanSoldier() const override { return false; }
	virtual void OnSpecificTargetOutOfRange(const FVector& TargetLocation) override;
	virtual float TakeDamage(float DamageAmount, FDamageEvent const& DamageEvent, AController* EventInstigator,
	                         AActor* DamageCauser) override;

protected:
	virtual void PostInitializeComponents() override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	virtual void UnitDies(const ERTSDeathType DeathType) override;

	virtual bool GetCanUseAutomaticCover() const override { return false; }
	virtual bool GetMayKeepAutomaticCover() const override { return false; }
	virtual bool GetMayRelocateFromCoverForStress() const override { return false; }

private:
	// Where the last hit pushed it, so that it falls that way when it dies of it.
	FVector M_PushOfLastHit = FVector::ZeroVector;
	FTimerHandle M_GrowthTimer;
	bool bM_IsQuickOnGrowth = false;

	// Where the present chase runs to, and the earliest time for a new path.
	FVector M_ChaseGoal = FVector::ZeroVector;
	double M_NextChaseTime = 0.0;

	/** The host moves the creatures, so only the host asks for the ground they stand on. */
	void BeginPlay_InitGrowthCheck();
	void UpdateSpeedOnGrowth();

	/** @return Whether the way it already runs still leads to the prey. */
	bool GetIsChaseUpToDate(const FVector& Goal) const;
	bool GetIsFighting() const;
};
