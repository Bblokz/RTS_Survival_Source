// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "ExperienceLevelBehaviour.h"

#include "SquadExperienceBehaviour.generated.h"

class ASquadController;

/**
 * @brief Experience (veterancy) behaviour for squads.
 * Health, vision and walk-speed multipliers go through ASquadController::ApplyExperienceStatMultipliers, which scales
 * every soldier and keeps the bonus through reinforcements; weapon changes are re-applied to the weapons of
 * reinforced soldiers.
 * @note Set per level on the squad's experience component (LevelUpBehaviourPerLevel).
 */
UCLASS()
class RTS_SURVIVAL_API USquadExperienceBehaviour : public UExperienceLevelBehaviour
{
	GENERATED_BODY()

protected:
	virtual void OnRemoved(AActor* BehaviourOwner) override;

	virtual void ApplyOwnerComponentMultipliers() override;
	virtual void RestoreOwnerComponentMultipliers() override;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Behaviour|Experience Multipliers")
	float SquadMovementSpeedMultiplier = 1.0f;

private:
	void ApplyPendingStacksToSquad();
	void RegisterSquadFullyLoadedCallback(ASquadController* SquadController);
	void RegisterReinforcementCallback(ASquadController* SquadController);
	void UnregisterReinforcementCallback();
	void OnSquadReinforcementDataApplied();

	bool TryGetSquadController(ASquadController*& OutSquadController);

	UPROPERTY()
	TWeakObjectPtr<ASquadController> M_SquadController;

	// Stacks that still need to reach the squad because it was not fully loaded when they were added.
	int32 M_PendingStackCount = 0;
	// Stacks whose stat multipliers are on the squad; restore divides them off again.
	int32 M_AppliedStackCount = 0;

	FDelegateHandle M_ReinforcementHandle;
	bool bM_HasRegisteredSquadLoadedCallback = false;
};
