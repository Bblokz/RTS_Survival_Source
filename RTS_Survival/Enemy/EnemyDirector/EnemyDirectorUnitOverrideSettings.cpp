// Copyright (C) Bas Blokzijl - All rights reserved.

#include "EnemyDirectorUnitOverrideSettings.h"

#include "EnemyDirector.h"
#include "EnemyDirectorUnitOverridesDataAsset.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

UEnemyDirectorUnitOverrideSettings::UEnemyDirectorUnitOverrideSettings()
{
	CategoryName = TEXT("Game");
	SectionName = TEXT("Enemy Director Unit Overrides");
}

const UEnemyDirectorUnitOverridesDataAsset*
UEnemyDirectorUnitOverrideSettings::GetUnitOverridesDataAsset() const
{
	if (M_UnitOverridesDataAsset.IsNull())
	{
		return nullptr;
	}

	return M_UnitOverridesDataAsset.LoadSynchronous();
}

const FEnemyDirectorUnitOverrides* UEnemyDirectorUnitOverrideSettings::FindDirectorUnitOverrides(
	const EEnemyDirector EnemyDirector)
{
	if (EnemyDirector == EEnemyDirector::DirectorOfShield)
	{
		return nullptr;
	}

	const UEnemyDirectorUnitOverrideSettings* const OverrideSettings = GetDefault<UEnemyDirectorUnitOverrideSettings>();
	if (not IsValid(OverrideSettings))
	{
		RTSFunctionLibrary::ReportError(
			"Could not get the enemy director unit override developer settings."
			"\n See UEnemyDirectorUnitOverrideSettings::FindDirectorUnitOverrides");
		return nullptr;
	}

	const UEnemyDirectorUnitOverridesDataAsset* const OverrideDataAsset = OverrideSettings->GetUnitOverridesDataAsset();
	if (not IsValid(OverrideDataAsset))
	{
		RTSFunctionLibrary::ReportError(
			"No valid enemy director unit overrides Data Asset is configured in Project Settings."
			"\n See UEnemyDirectorUnitOverrideSettings::FindDirectorUnitOverrides");
		return nullptr;
	}

	const FEnemyDirectorUnitOverrides* const UnitOverrides = OverrideDataAsset->FindOverrides(EnemyDirector);
	if (UnitOverrides == nullptr)
	{
		RTSFunctionLibrary::ReportError(
			"No unit overrides are available for enemy director: " + UEnum::GetValueAsString(EnemyDirector) +
			"\n See UEnemyDirectorUnitOverrideSettings::FindDirectorUnitOverrides");
	}
	return UnitOverrides;
}
