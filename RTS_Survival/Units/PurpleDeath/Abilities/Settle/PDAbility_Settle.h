// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RTS_Survival/Units/PurpleDeath/Abilities/Core/PDAbilityComponent.h"
#include "PDAbility_Settle.generated.h"

class APDSporeFog;
class UPDCloudComponent;

/** The rules of Settle that need no map. The numbers behind them are at the top of PDAbility_Settle.cpp. */
namespace PDAbilitySettleRules
{
	// Small swarms that come out of one bank.
	constexpr int32 NumSwarms = 2;

	/** @return Tag of the small swarms; other abilities leave units with it alone. */
	RTS_SURVIVAL_API FName GetSmallSwarmTag();

	RTS_SURVIVAL_API float GetBankSeconds();
	RTS_SURVIVAL_API float GetCooldownSeconds();

	/** @return Age of the bank at which the small swarm of this number (0 or 1) comes out. */
	RTS_SURVIVAL_API float GetSwarmSeconds(int32 Index);

	/** @return What the glass spicules take each second; 0 for what is neither a soldier nor a vehicle. */
	RTS_SURVIVAL_API float GetDamagePerSecond(bool bIsSoldier, bool bIsVehicle);

	/** @return How full the bank looks at this age, 1 to 0: it settles flat, stays and thins out at the end. */
	RTS_SURVIVAL_API float GetShareWanted(float AgeSeconds);

	/**
	 * @return The share for the next frame. Never drops far at once, because the cloud takes a sudden loss for fire and
	 * glows.
	 */
	RTS_SURVIVAL_API float StepShare(float Current, float AgeSeconds);
}

/**
 * @brief The fog that a Spore Fog leaves behind. It stays where it is: glass spicules hurt the hostile soldiers and
 * vehicles in it, it blinds them and hides friends like the Spore Fog itself, and it slowly brings up two small Purple
 * Swarms. It lives on when the body that left it dies. Host and single player only.
 * @note No Blueprint: it takes the cloud mesh and materials from the unit that left it.
 */
UCLASS(NotPlaceable, Transient)
class RTS_SURVIVAL_API APDSettledFogBank : public AActor
{
	GENERATED_BODY()

public:
	APDSettledFogBank();

	/** @brief Call once, straight after spawning. @param Player Owner of the bank and of its swarms. */
	void SettleFrom(APDSporeFog& Body, uint8 Player);

	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	UPROPERTY()
	TObjectPtr<UPDCloudComponent> M_Cloud;

	// Gets the kills while it lives.
	TWeakObjectPtr<AActor> M_Body;
	uint8 M_Player = 0;
	float M_AgeSeconds = 0.f;
	float M_Share = 1.f;
	FTimerHandle M_PulseTimer;
	FTimerHandle M_SwarmTimers[PDAbilitySettleRules::NumSwarms];

	void SettleFrom_CopyLook(const UPDCloudComponent& Source);
	void SettleFrom_StartTimers();
	/** Hurts and blinds the hostiles in it and hides the friends. */
	void Pulse();
	void Prick(AActor& Victim);
	void SpawnSmallSwarm(int32 Index);
	void MakeSmall(AActor& Swarm) const;
};

/** @brief Settle: the Spore Fog leaves an APDSettledFogBank where it is and drifts on. */
UCLASS()
class RTS_SURVIVAL_API UPDAbility_Settle : public UPDAbilityComponent
{
	GENERATED_BODY()

public:
	virtual EPDAbility GetAbility() const override { return EPDAbility::Settle; }
	virtual EPDAbilityTarget GetTargeting() const override { return EPDAbilityTarget::Instant; }
	virtual FText GetDisplayName() const override;
	virtual FText GetDescription() const override;
	virtual int32 GetCooldownSeconds() const override;
	virtual bool CanActivate(const FVector& Point, const AActor* Target) const override;

protected:
	virtual bool DoAbility(const FVector& Point, AActor* Target) override;
};
