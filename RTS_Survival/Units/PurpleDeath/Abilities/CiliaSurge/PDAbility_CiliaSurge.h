// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Units/PurpleDeath/Abilities/Core/PDAbilityComponent.h"
#include "PDAbility_CiliaSurge.generated.h"

class ATankMaster;
class UNiagaraComponent;
class UNiagaraSystem;
class USoundBase;
class UTrackPathFollowingComponent;

/**
 * @brief The Burster beats its hairs: a short sprint in which it can hardly turn.
 *
 * Speed is raised on the path follower and taken off again by division, as other speed modifiers of the game do, so
 * whatever changed the speed in between stays. Turning is a mobility restriction of the tank under this component's own
 * name, so clearing it leaves every other restriction alone, the swelling of the Burster included.
 */
UCLASS()
class RTS_SURVIVAL_API UPDAbility_CiliaSurge : public UPDAbilityComponent
{
	GENERATED_BODY()

public:
	UPDAbility_CiliaSurge();

	virtual EPDAbility GetAbility() const override { return EPDAbility::CiliaSurge; }
	virtual FText GetDisplayName() const override;
	virtual FText GetDescription() const override;
	virtual int32 GetCooldownSeconds() const override;
	virtual bool CanActivate(const FVector& Point, const AActor* Target) const override;

	static float GetSurgeSeconds();
	static float GetSpeedMultiplier();
	/** @return Share of its turning that it keeps during the sprint. */
	static float GetTurnShare();

	/** @return The speed during the sprint of a creature that wants to drive at Speed. */
	static float GetSurgeSpeed(float Speed);

	/**
	 * @return The speed to give back after the sprint: exactly SpeedBefore when nothing else touched the speed,
	 * otherwise the present speed without the sprint's share.
	 * @param CurrentSpeed What the path follower wants to drive at now.
	 * @param SpeedBefore What it wanted to drive at when the sprint began.
	 */
	static float GetRestoredSpeed(float CurrentSpeed, float SpeedBefore);

	/** @return Whether the sprint is over, by its time or because the creature cannot go on with it. */
	static bool GetHasSurgeEnded(float SecondsRunning, bool bOwnerCanGoOn);

protected:
	virtual bool DoAbility(const FVector& Point, AActor* Target) override;
	virtual void OnDeactivated() override;

private:
	// Optional art; unset until there is some.
	UPROPERTY()
	TSoftObjectPtr<UNiagaraSystem> M_TrailEffect;

	UPROPERTY()
	TSoftObjectPtr<USoundBase> M_SurgeSound;

	TWeakObjectPtr<UNiagaraComponent> M_Trail;
	TWeakObjectPtr<UTrackPathFollowingComponent> M_RaisedPathFollower;
	FTimerHandle M_SurgeTimer;
	float M_SpeedBefore = 0.f;
	float M_SecondsRunning = 0.f;

	ATankMaster* GetOwnerTank() const;
	UTrackPathFollowingComponent* GetOwnerPathFollower() const;
	/** @return Whether the creature is in a state to sprint: alive, on the ground and not about to burst. */
	bool GetOwnerCanSprint() const;
	void UpdateSurge();
	void RestoreSpeed();
	void StartLooks();
	void StopLooks();
};
