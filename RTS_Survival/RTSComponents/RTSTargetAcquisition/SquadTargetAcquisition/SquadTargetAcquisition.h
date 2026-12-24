// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/RTSComponents/RTSTargetAcquisition/RTSTargetAcquisition.h"
#include "SquadTargetAcquisition.generated.h"

class ASquadController;

/**
 * @brief Used by squad controllers once all squad units are loaded so aggro searches use the final squad loadout.
 */
UCLASS(ClassGroup=(Custom), meta=(BlueprintSpawnableComponent))
class USquadTargetAcquisition : public URTSTargetAcquisition
{
	GENERATED_BODY()

public:
	/** Called by a cargo whose passengers engage on their own; the search stops by itself once they left. */
	void OnEnteredCargoWithOwnTargets();

protected:
	virtual void BeginPlay() override;
	virtual void IssueAttackClosestVisibleTargetInAggroRange(AActor* TargetActor) override;
	virtual ETargetPreference GetOwnerTargetPreference() const override;
	virtual bool CanAggroEnemies() const override;
	virtual float GetOwnerRange() const override;
	virtual bool IsAggroTimerAllowed() const override;
	virtual void OnTargetsFound(const TArray<AActor*>& Targets) override;

private:
	bool GetIsInsideCargoWithOwnTargets() const;
	/** @return Whether the squad can hit the actor from its seat. */
	bool GetIsInWeaponRange(const AActor* TargetActor) const;
	/** @brief Passengers cannot follow a target that drives off, so their own attack on it ends here. */
	void StopOwnAttackOutOfRange();

	// The attack this component started while the squad sat in a cargo with own targets.
	UPROPERTY()
	TWeakObjectPtr<AActor> M_OwnCargoTarget;
	uint64 M_OwnCargoAttackSerial = 0;
	bool bM_HasOwnCargoAttack = false;

	UPROPERTY()
	TWeakObjectPtr<ASquadController> M_OwningSquad;
	[[nodiscard]] bool GetIsValidOwningSquad() const;
	void OnCargo_Debugging() const;
};
