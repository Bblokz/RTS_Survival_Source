// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "ExperienceLevelBehaviour.h"

#include "DefenseExperienceBehaviour.generated.h"

class ACPPTurretsMaster;

/**
 * @brief Experience behaviour for weapon pits and bunkers (building expansions): the weapon, health and vision
 * multipliers of the base, plus a turret traverse multiplier for the expansion's turrets.
 * The three "Steady crew" levels below are the project-wide defaults (UVeterancyFXSettings::M_DefaultDefenseLevelUpBehaviours).
 */
UCLASS()
class UDefenseExperienceBehaviour : public UExperienceLevelBehaviour
{
	GENERATED_BODY()

public:
	UDefenseExperienceBehaviour();

protected:
	virtual void OnAdded(AActor* BehaviourOwner) override;
	virtual void OnRemoved(AActor* BehaviourOwner) override;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Behaviour|Experience Multipliers")
	float TurretRotationSpeedMultiplier = 1.0f;

private:
	void ApplyTurretRotationSpeedMultiplier();
	void RestoreTurretRotationSpeedMultiplier();

	// The traverse speed each turret had before this behaviour sped it up, so removing the behaviour puts it back.
	UPROPERTY()
	TMap<TWeakObjectPtr<ACPPTurretsMaster>, float> M_BaseRotationSpeedByTurret;
};

/** @brief Steady crew, veterancy level 1: the crew reloads 10% faster. */
UCLASS()
class UDefenseExperienceLvl1Behaviour : public UDefenseExperienceBehaviour
{
	GENERATED_BODY()

public:
	UDefenseExperienceLvl1Behaviour();
};

/** @brief Steady crew, veterancy level 2: 15% more accurate. */
UCLASS()
class UDefenseExperienceLvl2Behaviour : public UDefenseExperienceBehaviour
{
	GENERATED_BODY()

public:
	UDefenseExperienceLvl2Behaviour();
};

/** @brief Steady crew, veterancy level 3: 15% more health and the gun traverses 20% faster. */
UCLASS()
class UDefenseExperienceLvl3Behaviour : public UDefenseExperienceBehaviour
{
	GENERATED_BODY()

public:
	UDefenseExperienceLvl3Behaviour();
};
