// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderEnemyController.h"

#include "Components/SceneComponent.h"
#include "RTS_Survival/Enemy/EnemyDirector/EnemyDirector.h"
#include "RTS_Survival/Enemy/StrategicAI/Component/EnemyStrategicAIComponent.h"
#include "RTS_Survival/Enemy/StrategicAI/StochasticDecisionTree/StochasticDecisionTree.h"

AWorldBuilderEnemyController::AWorldBuilderEnemyController(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	if (not GetRootComponent())
	{
		SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("MissionEnemyAnchor")));
	}
	// Only the forces that the map maker placed fight; nothing in a mission starts the strategic AI.
	M_EnemyAIMissionSettings.StrategicAIThinkingStartCondition =
		EEnemyStrategicAIThinkingStartCondition::StartAfterMissionTrigger;
	M_EnemyAIMissionSettings.bAllowUnitTraining = false;
	M_EnemyAIMissionSettings.bAllowBuilding = false;
	M_EnemyAIMissionSettings.bAllowDirectControlStochasticDecisionTree = false;
	M_EnemyAIMissionSettings.bUnitsAttackMoveBetweenWaypoints = true;
}

void AWorldBuilderEnemyController::BeginPlay()
{
	if (not IsValid(M_StochasticDecisionTree))
	{
		// The base class wants a tree even when the strategic AI never runs.
		M_StochasticDecisionTree = NewObject<UStochasticDecisionTree>(this);
	}
	Super::BeginPlay();
}

void AWorldBuilderBaseController::InitFromSettings(const FWorldBuilderEnemyAI& Settings, const int32 Player)
{
	M_Settings = Settings;
	M_EnemyAIMissionSettings.MaxAliveBuildingTrainedUnits = Settings.ArmyLimit;
	constexpr bool bUseStrikeDivision = false;
	ConfigureSkirmishPlayer(Player, bUseStrikeDivision, Settings.Personality, Settings.BuildFocus,
	                        Settings.bIsForge ? EEnemyDirector::DirectorOfForge : EEnemyDirector::DirectorOfShield);
}

void AWorldBuilderBaseController::ApplyDifficultyBonus(const FSkirmishDifficultyBonus& Bonus)
{
	Super::ApplyDifficultyBonus(Bonus);
	UEnemyStrategicAIComponent* const Strategy = GetEnemyStrategicAIComponent();
	if (not IsValid(Strategy))
	{
		// Super reported it.
		return;
	}
	// The difficulty has just set its own multipliers; the map's setting comes on top.
	Strategy->SetIncomeMultipliers(Strategy->GetHarvestIncomeMultiplier() * M_Settings.EconomySpeed,
	                               Strategy->GetPassiveIncomeMultiplier() * M_Settings.EconomySpeed);
}

bool AWorldBuilderBaseController::GetMayAttack() const
{
	constexpr float SecondsPerMinute = 60.f;
	return GetWorld()->GetTimeSeconds() >= M_Settings.QuietMinutes * SecondsPerMinute;
}

void AWorldBuilderBaseController::FilterEnemyGlobalAbilityOptions(const TArray<UGlobalAbility*>& AvailableAbilities,
                                                                  TArray<TTuple<UGlobalAbility*, FVector>>& InOutOptions) const
{
	if (not GetMayAttack())
	{
		InOutOptions.Reset();
		return;
	}
	Super::FilterEnemyGlobalAbilityOptions(AvailableAbilities, InOutOptions);
}
