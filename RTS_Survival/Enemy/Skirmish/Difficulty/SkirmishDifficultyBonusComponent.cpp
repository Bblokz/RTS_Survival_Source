// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Enemy/Skirmish/Difficulty/SkirmishDifficultyBonusComponent.h"
#include "RTS_Survival/Game/Coop/Enemy/Policy/CoopEnemyPolicy.h"

#include "RTS_Survival/Game/Net/RTSNetRole.h"

#include "EngineUtils.h"
#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Enemy/MissionPlacement/EnemyPlacementTypes.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishEnemyController.h"
#include "RTS_Survival/Enemy/StrategicAI/Component/EnemyStrategicAIComponent.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/RTSComponents/ExperienceComponent/ExperienceComponent.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Tanks/TrackedTank/TrackedTankMaster.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace SkirmishDifficultyBonusPrivate
{
	const TCHAR* const DefaultSettingsPath =
		TEXT("/Game/RTS_Survival/Blueprints/Player/EnemySkirmish/DA_SkirmishDifficultyBonuses.DA_SkirmishDifficultyBonuses");
	// First try after the controller handed its settings to the strategic AI; then once per interval.
	constexpr float FirstApplyDelaySeconds = 0.5f;
	constexpr float ApplyRetrySeconds = 1.f;
	// A match whose difficulty is still unknown after this many tries plays without a bonus.
	constexpr int32 MaxDifficultyAttempts = 60;
	constexpr float PromoteIntervalSeconds = 3.f;
	// Dead units are dropped from the promoted set once it holds more than this.
	constexpr int32 PromotedUnitsPruneThreshold = 128;
}

USkirmishDifficultyBonusComponent::USkirmishDifficultyBonusComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	Settings = TSoftObjectPtr<USkirmishDifficultyBonusSettings>(
		FSoftObjectPath(SkirmishDifficultyBonusPrivate::DefaultSettingsPath));
}

void USkirmishDifficultyBonusComponent::ScaleAttackTiming(const FSkirmishDifficultyBonus& Bonus,
                                                          int32& InOutMinimum, int32& InOutMaximum,
                                                          double& InOutCooldown)
{
	const float SizeMultiplier = FMath::Max(Bonus.AttackSizeMultiplier, KINDA_SMALL_NUMBER);
	InOutMinimum = FMath::Max(1, FMath::RoundToInt(InOutMinimum * SizeMultiplier));
	InOutMaximum = FMath::Max(InOutMinimum, FMath::RoundToInt(InOutMaximum * SizeMultiplier));
	InOutCooldown = FMath::Max(0.0, InOutCooldown * FMath::Max(Bonus.AttackCooldownMultiplier, KINDA_SMALL_NUMBER));
}

void USkirmishDifficultyBonusComponent::BeginPlay()
{
	Super::BeginPlay();
	if (not GetOwner() || not GetOwner()->HasAuthority() || FRTSNetRole::GetIsConnectedClient(*this) || not IsValid(GetWorld()))
	{
		return;
	}
	// Not now: the skirmish setup may set the difficulty after the controller spawned, and the strategic AI takes
	// its starting points during the controller's BeginPlay.
	GetWorld()->GetTimerManager().SetTimer(M_ApplyTimer, this, &USkirmishDifficultyBonusComponent::TryApplyBonus,
	                                       SkirmishDifficultyBonusPrivate::ApplyRetrySeconds, true,
	                                       SkirmishDifficultyBonusPrivate::FirstApplyDelaySeconds);
}

void USkirmishDifficultyBonusComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_ApplyTimer);
		World->GetTimerManager().ClearTimer(M_PromoteTimer);
	}
	Super::EndPlay(EndPlayReason);
}

void USkirmishDifficultyBonusComponent::TryApplyBonus()
{
	ERTSGameDifficulty Difficulty = ERTSGameDifficulty::NewToRTS;
	if (not TryGetDifficulty(Difficulty))
	{
		if (++M_DifficultyAttempts < SkirmishDifficultyBonusPrivate::MaxDifficultyAttempts)
		{
			return;
		}
		GetWorld()->GetTimerManager().ClearTimer(M_ApplyTimer);
		UE_LOG(LogTemp, Warning, TEXT("RTS_SKIRMISH_DIFFICULTY owner=%s no difficulty known; the AI plays without a bonus."),
		       *GetNameSafe(GetOwner()));
		// It still gets its starting units, as on Normal.
		if (ASkirmishEnemyController* const Controller = GetController())
		{
			Controller->SpawnStartingForce(ERTSGameDifficulty::Normal);
		}
		return;
	}
	GetWorld()->GetTimerManager().ClearTimer(M_ApplyTimer);
	const USkirmishDifficultyBonusSettings* const BonusSettings = GetSettings();
	ApplyBonus(Difficulty, BonusSettings->GetForDifficulty(Difficulty));
}

bool USkirmishDifficultyBonusComponent::TryGetDifficulty(ERTSGameDifficulty& OutDifficulty) const
{
#if !UE_BUILD_SHIPPING
	if (FCoopEnemyPolicy::AppliesTo(this))
	{
		OutDifficulty = FCoopEnemyPolicy::Active->Difficulty();
		return true;
	}
	// Tests: -SkirmishDifficulty=Ironman.
	FString CommandLineDifficulty;
	if (FParse::Value(FCommandLine::Get(), TEXT("SkirmishDifficulty="), CommandLineDifficulty))
	{
		const int64 Value = StaticEnum<ERTSGameDifficulty>()->GetValueByNameString(CommandLineDifficulty);
		if (Value != INDEX_NONE)
		{
			OutDifficulty = static_cast<ERTSGameDifficulty>(Value);
			return true;
		}
		RTSFunctionLibrary::ReportError("-SkirmishDifficulty=" + CommandLineDifficulty + " is no difficulty.");
	}
#endif
	return EnemyPlacement::TryGetGameDifficulty(this, OutDifficulty);
}

const USkirmishDifficultyBonusSettings* USkirmishDifficultyBonusComponent::GetSettings() const
{
	if (const USkirmishDifficultyBonusSettings* const Asset = Settings.LoadSynchronous())
	{
		return Asset;
	}
	return GetDefault<USkirmishDifficultyBonusSettings>();
}

void USkirmishDifficultyBonusComponent::ApplyBonus(const ERTSGameDifficulty Difficulty,
                                                   const FSkirmishDifficultyBonus& Bonus)
{
	ASkirmishEnemyController* const Controller = GetController();
	UEnemyStrategicAIComponent* const Strategy = IsValid(Controller)
		                                             ? Controller->GetEnemyStrategicAIComponent()
		                                             : nullptr;
	if (not IsValid(Strategy))
	{
		RTSFunctionLibrary::ReportError("Skirmish difficulty bonus on " + GetNameSafe(GetOwner()) +
			" found no skirmish controller with a strategic AI; the AI plays without a bonus.");
		return;
	}
	M_Bonus = Bonus;
	M_AppliedDifficulty = Difficulty;
	bM_IsBonusApplied = true;
	Strategy->SetIncomeMultipliers(Bonus.HarvestIncomeMultiplier, Bonus.PassiveIncomeMultiplier);
	Controller->ApplyDifficultyBonus(Bonus);
	// The starting units depend on the difficulty too, so they come now rather than at BeginPlay.
	Controller->SpawnStartingForce(Difficulty);
	UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_DIFFICULTY player=%d difficulty=%s source=%s %s training=%d building=%d"),
	       Controller->GetControlledPlayer(), *StaticEnum<ERTSGameDifficulty>()->GetNameStringByValue(
		       static_cast<int64>(Difficulty)),
	       Settings.Get() ? TEXT("asset") : TEXT("code"), *Bonus.Describe(),
	       Strategy->GetEditableEnemyTrainingState().TrainingPoints, Strategy->GetBuildingPoints());
	if (Bonus.StartingVeterancyRanks <= 0)
	{
		return;
	}
	PromoteNewUnits();
	GetWorld()->GetTimerManager().SetTimer(M_PromoteTimer, this, &USkirmishDifficultyBonusComponent::PromoteNewUnits,
	                                       SkirmishDifficultyBonusPrivate::PromoteIntervalSeconds, true);
}

void USkirmishDifficultyBonusComponent::PromoteNewUnits()
{
	const ASkirmishEnemyController* const Controller = GetController();
	if (not IsValid(Controller) || not IsValid(GetWorld()))
	{
		return;
	}
	const int32 Player = Controller->GetControlledPlayer();
	int32 PromotedCount = 0;
	for (TActorIterator<ASquadController> It(GetWorld()); It; ++It)
	{
		PromotedCount += TryPromoteUnit(**It, Player) ? 1 : 0;
	}
	for (TActorIterator<ATrackedTankMaster> It(GetWorld()); It; ++It)
	{
		if (FRTSNetRole::GetIsLingeringDeadPawn(*It))
		{
			continue;
		}
		PromotedCount += TryPromoteUnit(**It, Player) ? 1 : 0;
	}
	for (TActorIterator<ABuildingExpansion> It(GetWorld()); It; ++It)
	{
		// Weapon pits and bunkers, once they stand: construction would put the cached materials (no camo) back.
		if (not It->GetIsStanding())
		{
			continue;
		}
		PromotedCount += TryPromoteUnit(**It, Player) ? 1 : 0;
	}
	if (PromotedCount > 0)
	{
		UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_DIFFICULTY_VETERANCY player=%d promoted=%d tracked=%d rank=%d"),
		       Player, PromotedCount, M_PromotedUnits.Num(), M_Bonus.StartingVeterancyRanks);
	}
	if (M_PromotedUnits.Num() > SkirmishDifficultyBonusPrivate::PromotedUnitsPruneThreshold)
	{
		PruneDeadPromotedUnits();
	}
}

bool USkirmishDifficultyBonusComponent::TryPromoteUnit(AActor& Unit, const int32 Player)
{
	if ((FCoopEnemyPolicy::AppliesTo(this) && not FCoopEnemyPolicy::Active->Promote(&Unit)) || M_PromotedUnits.Contains(&Unit))
	{
		return false;
	}
	const URTSComponent* const RTSComponent = Unit.FindComponentByClass<URTSComponent>();
	if (not IsValid(RTSComponent) || RTSComponent->GetOwningPlayer() != Player)
	{
		return false;
	}
	URTSExperienceComp* const Experience = Unit.FindComponentByClass<URTSExperienceComp>();
	// Levels are set up in the unit's BeginPlay; a unit spawned this frame is promoted on the next sweep.
	if (not IsValid(Experience) || Experience->GetLevelCount() <= 0)
	{
		return false;
	}
	const int32 TargetLevel = FMath::Min(M_Bonus.StartingVeterancyRanks, Experience->GetLevelCount()) - 1;
	Experience->GrantLevelsUpTo(TargetLevel);
	M_PromotedUnits.Add(&Unit);
	UE_LOG(LogTemp, Verbose, TEXT("RTS_SKIRMISH_DIFFICULTY promoted unit=%s player=%d level=%d"),
	       *GetNameSafe(&Unit), Player, Experience->GetCurrentLevel());
	return true;
}

void USkirmishDifficultyBonusComponent::PruneDeadPromotedUnits()
{
	for (auto It = M_PromotedUnits.CreateIterator(); It; ++It)
	{
		if (not It->IsValid())
		{
			It.RemoveCurrent();
		}
	}
}

ASkirmishEnemyController* USkirmishDifficultyBonusComponent::GetController() const
{
	return Cast<ASkirmishEnemyController>(GetOwner());
}
