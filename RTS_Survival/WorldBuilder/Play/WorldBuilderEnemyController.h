// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyController.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishEnemyController.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderMission.h"

#include "WorldBuilderEnemyController.generated.h"

/**
 * @brief The enemy of a mission map made in the world builder: it commands the waves, patrols and drops of the map, but
 * builds no base and trains nothing. UWorldBuilderMissionSubsystem spawns it.
 */
UCLASS(NotPlaceable)
class AWorldBuilderEnemyController : public AEnemyController
{
	GENERATED_BODY()

public:
	AWorldBuilderEnemyController(const FObjectInitializer& ObjectInitializer);

protected:
	virtual void BeginPlay() override;
};

/**
 * @brief The enemy of a mission map that builds a base: the skirmish AI with the settings of the map's Enemy AI panel.
 * It also commands the forces that the map maker placed. Call InitFromSettings before FinishSpawning.
 */
UCLASS(NotPlaceable)
class AWorldBuilderBaseController : public ASkirmishEnemyController
{
	GENERATED_BODY()

public:
	void InitFromSettings(const FWorldBuilderEnemyAI& Settings, int32 Player);

	virtual void ApplyDifficultyBonus(const FSkirmishDifficultyBonus& Bonus) override;
	virtual bool GetMayAttack() const override;
	virtual void FilterEnemyGlobalAbilityOptions(const TArray<UGlobalAbility*>& AvailableAbilities,
	                                             TArray<TTuple<UGlobalAbility*, FVector>>& InOutOptions) const override;

private:
	FWorldBuilderEnemyAI M_Settings;
};
