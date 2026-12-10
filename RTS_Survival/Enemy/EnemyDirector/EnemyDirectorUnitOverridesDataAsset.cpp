// Copyright (C) Bas Blokzijl - All rights reserved.

#include "EnemyDirectorUnitOverridesDataAsset.h"

#include "EnemyDirector.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingOptions/TrainingOptions.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace EnemyDirectorUnitOverrides
{
	void AddUnitClass(
		const FTrainingOption& TrainingOption,
		const TSoftClassPtr<AActor>& UnitClass,
		TMap<FTrainingOption, TSoftClassPtr<AActor>>& OutUnitClasses)
	{
		if (TrainingOption.IsNone())
		{
			RTSFunctionLibrary::ReportError(
				"Enemy director unit overrides contain a None training option; the row is skipped."
				"\n See FEnemyDirectorUnitOverrides::CollectUnitClasses");
			return;
		}

		if (UnitClass.IsNull())
		{
			RTSFunctionLibrary::ReportError(
				"Enemy director unit override has no class for option: " + TrainingOption.GetTrainingName() +
				"\n See FEnemyDirectorUnitOverrides::CollectUnitClasses");
			return;
		}

		OutUnitClasses.Add(TrainingOption, UnitClass);
	}
}

void FEnemyDirectorUnitOverrides::CollectUnitClasses(TMap<FTrainingOption, TSoftClassPtr<AActor>>& OutUnitClasses) const
{
	for (const FTankTrainingOptionSetup& UnitOverride : M_TankOverrides)
	{
		EnemyDirectorUnitOverrides::AddUnitClass(
			FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(UnitOverride.TankSubtype)),
			UnitOverride.UnitClass, OutUnitClasses);
	}
	for (const FSquadTrainingOptionSetup& UnitOverride : M_SquadOverrides)
	{
		EnemyDirectorUnitOverrides::AddUnitClass(
			FTrainingOption(EAllUnitType::UNType_Squad, static_cast<uint8>(UnitOverride.SquadSubtype)),
			UnitOverride.UnitClass, OutUnitClasses);
	}
	for (const FNomadicTrainingOptionSetup& UnitOverride : M_NomadicOverrides)
	{
		EnemyDirectorUnitOverrides::AddUnitClass(
			FTrainingOption(EAllUnitType::UNType_Nomadic, static_cast<uint8>(UnitOverride.NomadicSubtype)),
			UnitOverride.UnitClass, OutUnitClasses);
	}
	for (const FAircraftTrainingOptionSetup& UnitOverride : M_AircraftOverrides)
	{
		EnemyDirectorUnitOverrides::AddUnitClass(
			FTrainingOption(EAllUnitType::UNType_Aircraft, static_cast<uint8>(UnitOverride.AircraftSubtype)),
			UnitOverride.UnitClass, OutUnitClasses);
	}
}

const FEnemyDirectorUnitOverrides* UEnemyDirectorUnitOverridesDataAsset::FindOverrides(
	const EEnemyDirector EnemyDirector) const
{
	switch (EnemyDirector)
	{
	case EEnemyDirector::DirectorOfForge:
		return &M_DirectorOfForgeOverrides;
	case EEnemyDirector::DirectorOfHarvest:
		return &M_DirectorOfHarvestOverrides;
	case EEnemyDirector::DirectorOfShield:
	default:
		return nullptr;
	}
}
