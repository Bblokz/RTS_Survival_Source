// Copyright (C) Bas Blokzijl - All rights reserved.

#include "UnitDescriptionCatalog.h"

#include "RTS_Survival/GameUI/TrainingUI/TrainingOptions/TrainingOptions.h"
#include "RTS_Survival/Utils/RTSBlueprintFunctionLibrary.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponSystems.h"

FName UUnitDescriptionCatalog::GetNotesKey(const FTrainingOption& TrainingOption)
{
	if (TrainingOption.UnitType == EAllUnitType::UNType_BuildingExpansion)
	{
		return FName(URTSBlueprintFunctionLibrary::BP_GetBxpTypeString(
			static_cast<EBuildingExpansionType>(TrainingOption.SubtypeValue)));
	}
	return FName(TrainingOption.GetTrainingName());
}

FName UUnitDescriptionCatalog::GetStatsKey(const FSoftObjectPath& UnitClassPath)
{
	return UnitClassPath.GetLongPackageFName();
}

FText UUnitDescriptionCatalog::GetWeaponName(const FName WeaponRow) const
{
	if (const FText* const WrittenName = WeaponNames.Find(WeaponRow))
	{
		return *WrittenName;
	}
	return FText::FromString(Global_GetWeaponDisplayName(Global_GetWeaponNameFromFName(WeaponRow)));
}
