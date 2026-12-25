// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderEnemyController.h"

#include "Components/SceneComponent.h"
#include "RTS_Survival/Enemy/EnemyDirector/EnemyDirector.h"
#include "RTS_Survival/Enemy/StrategicAI/Component/EnemyStrategicAIComponent.h"
#include "RTS_Survival/Enemy/StrategicAI/StochasticDecisionTree/StochasticDecisionTree.h"
#include "WorldBuilderMissionSubsystem.h"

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
	SetGermanFaction(Settings.Faction == EWorldBuilderEnemyFaction::Breakthrough ? ERTSFaction::GerBreakthroughDoctrine
		                 : ERTSFaction::GerStrikeDivision);
	ConfigureSkirmishPlayer(Player, WorldBuilderEnemyFactions::GetIsGerman(Settings.Faction), Settings.Personality, Settings.BuildFocus,
	                        Settings.bIsForge ? EEnemyDirector::DirectorOfForge : EEnemyDirector::DirectorOfShield);
}

void AWorldBuilderBaseController::ApplyDifficultyBonus(const FSkirmishDifficultyBonus& Bonus)
{
	Super::ApplyDifficultyBonus(Bonus);
	// The difficulty has just set its own multipliers.
	M_DifficultyIncome.Reset();
	ApplyEconomySpeed();
}

void AWorldBuilderBaseController::ApplyEconomySpeed()
{
	UEnemyStrategicAIComponent* const Strategy = GetEnemyStrategicAIComponent();
	if (not IsValid(Strategy))
	{
		// The base class reported it.
		return;
	}
	if (not M_DifficultyIncome.IsSet())
	{
		M_DifficultyIncome = FVector2f(Strategy->GetHarvestIncomeMultiplier(), Strategy->GetPassiveIncomeMultiplier());
	}
	Strategy->SetIncomeMultipliers(M_DifficultyIncome->X * M_Settings.EconomySpeed, M_DifficultyIncome->Y * M_Settings.EconomySpeed);
}

void AWorldBuilderBaseController::SetIncomePercent(const int32 Percent)
{
	constexpr float Whole = 100.f;
	M_Settings.EconomySpeed = static_cast<float>(Percent) / Whole;
	ApplyEconomySpeed();
}

void AWorldBuilderBaseController::SetArmyLimit(const int32 MostUnits)
{
	M_Settings.ArmyLimit = MostUnits;
	M_EnemyAIMissionSettings.MaxAliveBuildingTrainedUnits = MostUnits;
	UEnemyStrategicAIComponent* const Strategy = GetEnemyStrategicAIComponent();
	if (IsValid(Strategy))
	{
		// The strategy has a copy of its own.
		Strategy->GetEditableStrategicAIBlackboard().StrategicAIMissionSettings.MaxAliveBuildingTrainedUnits = MostUnits;
	}
}

int32 AWorldBuilderBaseController::GetGermanUnitLimit(const int32 UsualLimit) const
{
	return M_Settings.ArmyLimit > 0 ? M_Settings.ArmyLimit : UsualLimit;
}

bool AWorldBuilderBaseController::GetMayAttack() const
{
	constexpr float SecondsPerMinute = 60.f;
	const UWorldBuilderMissionSubsystem* const Mission = GetWorld()->GetSubsystem<UWorldBuilderMissionSubsystem>();
	const float PlayedSeconds = IsValid(Mission) ? Mission->GetPlayedSeconds() : GetWorld()->GetTimeSeconds();
	return PlayedSeconds >= M_Settings.QuietMinutes * SecondsPerMinute;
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
