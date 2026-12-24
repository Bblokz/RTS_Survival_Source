// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/MasterObjects/HealthBase/HPActorObjectsMaster.h"
#include "RollingShield.generated.h"

/**
 * @brief One wheeled shield that stands on the ground as cover for two soldiers. Placed by URollingShieldsComponent;
 * it stays where it was placed when the vehicle drives away or dies, until it is shot down or taken up.
 * One actor per shield on purpose: the cover finder renews all points of an actor at once, so a lost shield does not
 * send the soldiers behind the others away.
 * @note SET IN BP: a static mesh component (SM_Puma_RollingShield), M_StandOffsets, BP_OnUnitDies.
 */
UCLASS()
class RTS_SURVIVAL_API ARollingShield : public AHPActorObjectsMaster
{
	GENERATED_BODY()

public:
	ARollingShield(const FObjectInitializer& ObjectInitializer);

	/**
	 * @brief Called right after spawning; the shield has no owner component to ask later.
	 * @param MaxHealth Full health of a shield.
	 * @param CurrentHealth Health it had when it was last taken up.
	 * @param OwningPlayer Player whose shots pass through it.
	 */
	void InitRollingShield(float MaxHealth, float CurrentHealth, uint8 OwningPlayer);

	/** @brief Removes the shield without death effects; the vehicle hangs it back on its side. */
	void TakeUp();

	float GetShieldHealth() const;

	virtual void NetCopy_PlayDeath(const FRTSNetDeathLook& Look, float LateSeconds) override;

protected:
	virtual void PostInitializeComponents() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void UnitDies(const ERTSDeathType DeathType) override;

	// Play the effects and destroy the shield here; also runs on the clients of a networked match.
	UFUNCTION(BlueprintImplementableEvent, Category="RollingShield")
	void BP_OnUnitDies();

private:
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> M_ShieldMesh;

	// Where soldiers hold, in the shield's space; they look along +X at the plate. From rolling_shields.json.
	UPROPERTY(EditDefaultsOnly, Category="RollingShield")
	TArray<FTransform> M_StandOffsets;

	bool GetIsValidShieldMesh() const;
	void RegisterCover();
	/** Takes the points away and sends the soldiers off at once. */
	void RemoveCover();
	bool bM_HasRegisteredCover = false;
};
