// Copyright (C) 2020-2026 Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Behaviours/Derived/ExperienceLevelBehaviour/ExperienceLevelBehaviour.h"
#include "BehSperberNightSight.generated.h"

/**
 * @brief Permanent buff of the Sperber Night Sight field kit: +10% vision radius and +20% accuracy on every weapon of
 * the Panther. Built on the veterancy buff, which already scales the fog-of-war vision radius and stacks with the
 * veterancy levels (each buff scales the radius it finds when it is added; veterancy buffs are never removed).
 * @note Added by UTE_SperberNightSightKit through UTechnologyEffect::BehaviourClassToApply.
 */
UCLASS()
class UBehSperberNightSight : public UExperienceLevelBehaviour
{
	GENERATED_BODY()

public:
	UBehSperberNightSight();

	float GetVisionRadiusMultiplier() const { return VisionRadiusMultiplier; }
	float GetAccuracyMultiplier() const { return BehaviourWeaponMultipliers.AccuracyMlt; }
};
