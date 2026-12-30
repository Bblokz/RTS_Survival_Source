// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "PDAbility_SinkholeRules.h"
#include "RTS_Survival/Units/PurpleDeath/Abilities/Core/PDAbilityComponent.h"
#include "PDAbility_Sinkhole.generated.h"

class APDReclaimer;
class ATrackedTankMaster;
class UNiagaraSystem;
class UPDAbility_SinkholeGrip;
class USoundBase;

/** Where one use of Sinkhole is. */
enum class EPDSinkholeStage : uint8
{
	Idle,
	// On its way to the vehicle.
	Travels,
	// It has it in its mouth; the vehicle goes down and lies there.
	Holds
};

/**
 * @brief Reclaimer: seizes a hostile vehicle and drags it part into the ground, where it is stuck for a few seconds and
 * still fires. The vehicle then comes up where it was. See UPDAbility_SinkholeGrip for what happens to the vehicle.
 *
 * The way there is a normal attack order, so the Reclaimer follows a vehicle that drives off; any other order given
 * before or while it holds ends the use, and so does its death.
 */
UCLASS()
class RTS_SURVIVAL_API UPDAbility_Sinkhole : public UPDAbilityComponent
{
	GENERATED_BODY()

public:
	UPDAbility_Sinkhole();

	virtual EPDAbility GetAbility() const override { return EPDAbility::Sinkhole; }
	virtual EPDAbilityTarget GetTargeting() const override { return EPDAbilityTarget::Actor; }
	virtual FText GetDisplayName() const override;
	virtual FText GetDescription() const override;
	virtual int32 GetCooldownSeconds() const override;
	virtual bool CanActivate(const FVector& Point, const AActor* Target) const override;

	virtual void TickComponent(float DeltaTime, ELevelTick TickType,
	                           FActorComponentTickFunction* ThisTickFunction) override;

protected:
	virtual bool DoAbility(const FVector& Point, AActor* Target) override;
	virtual void OnDeactivated() override;

	// Optional: soil that flies where the vehicle is pulled under.
	UPROPERTY(EditDefaultsOnly, Category = "Purple Death")
	TSoftObjectPtr<UNiagaraSystem> SeizeBurst;

	UPROPERTY(EditDefaultsOnly, Category = "Purple Death")
	TSoftObjectPtr<USoundBase> SeizeSound;

private:
	TWeakObjectPtr<ATrackedTankMaster> M_Victim;

	UPROPERTY()
	TWeakObjectPtr<UPDAbility_SinkholeGrip> M_Grip;

	// The attack order it travels and holds with; another serial means the player gave a new order.
	uint64 M_OrderSerial = 0;
	float M_TravelSeconds = 0.f;
	FDelegateHandle M_DeathHandle;
	EPDSinkholeStage M_Stage = EPDSinkholeStage::Idle;
	bool bM_MouthHolds = false;

	APDReclaimer* GetReclaimer() const;

	/**
	 * @param Clicked The vehicle or a part of it, such as its turret.
	 * @return The hostile vehicle that was meant and can be dragged now; null when there is none.
	 */
	ATrackedTankMaster* FindVictim(AActor* Clicked) const;
	FPDSinkholeVictim LookAtVictim(ATrackedTankMaster& Vehicle) const;
	static bool GetIsOnStructure(const AActor& Vehicle);
	bool GetIsOrderUnchanged() const;

	void TickTravels(APDReclaimer& Reclaimer, float DeltaSeconds);
	void TickHolds(APDReclaimer& Reclaimer);
	void Seize(APDReclaimer& Reclaimer, ATrackedTankMaster& Victim);
	void HoldWithMouth(APDReclaimer& Reclaimer, const FVector& Place);
	void RestartCooldown() const;
	/** Ends the use and the attack order it used, so the worker does not stay after the vehicle. */
	void StandDown();
	void OnReclaimerDies();
};
