// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CoopParisInventory.h"

#include "RTS_Survival/Game/Coop/Paris/CoopParisEngine.h"

#include "RTS_Survival/Enemy/EnemyDirector/EnemyDirectorUnitOverridesDataAsset.h"
#include "RTS_Survival/Enemy/EnemyDirector/EnemyDirectorUnitOverrideSettings.h"
#include "RTS_Survival/Game/Coop/Paris/Data/CoopParisData.h"
#include "RTS_Survival/Game/Coop/Paris/Enemy/CoopParisEnemyController.h"
#include "RTS_Survival/WorldBuilder/Coop/WorldBuilderCoopArrival.h"
#include "UObject/UnrealType.h"

namespace CoopParisInventoryPrivate
{
	void AddClassesOf(const UObject& Object, TArray<FString>& Paths)
	{
		for (TPropertyValueIterator<FSoftClassProperty> It(Object.GetClass(), &Object); It; ++It)
		{
			const bool bIsSaved = not It.Key()->HasAnyPropertyFlags(CPF_Transient | CPF_EditorOnly | CPF_Deprecated);
			const FSoftObjectPath Path = It.Key()->GetPropertyValue(It.Value()).ToSoftObjectPath();
			if (bIsSaved && not Path.IsNull())
			{
				Paths.AddUnique(Path.ToString());
			}
		}
	}

	void AddClassesOfEnemyBase(TArray<FString>& Paths)
	{
		ACoopParisEnemyController* const Controller = GetMutableDefault<ACoopParisEnemyController>();
		AddClassesOf(*Controller, Paths);
		TArray<UObject*> Parts;
		Controller->GetDefaultSubobjects(Parts);
		for (const UObject* const Part : Parts)
		{
			AddClassesOf(*Part, Paths);
		}
	}

	void AddClassesOfHarvest(TArray<FString>& Paths)
	{
		const FEnemyDirectorUnitOverrides* const Harvest =
			UEnemyDirectorUnitOverrideSettings::FindDirectorUnitOverrides(EEnemyDirector::DirectorOfHarvest);
		if (not Harvest)
		{
			return;
		}
		TMap<FTrainingOption, TSoftClassPtr<AActor>> Classes;
		Harvest->CollectUnitClasses(Classes);
		for (const TPair<FTrainingOption, TSoftClassPtr<AActor>>& Class : Classes)
		{
			Paths.AddUnique(Class.Value.ToSoftObjectPath().ToString());
		}
	}

	void AddClassesOfArrival(TArray<FString>& Paths)
	{
		const UCoopBerlinArrival* const Units = WorldBuilderCoopArrival::LoadUnits();
		if (not IsValid(Units))
		{
			return;
		}
		for (const TPair<EBerlinArrivalUnit, TSoftClassPtr<AActor>>& Unit : Units->Classes)
		{
			Paths.AddUnique(Unit.Value.ToSoftObjectPath().ToString());
		}
	}
}

TArray<FString> CoopParisInventory::ListClasses()
{
	TArray<FString> Paths;
	CoopParisInventoryPrivate::AddClassesOfArrival(Paths);
	CoopParisInventoryPrivate::AddClassesOfEnemyBase(Paths);
	CoopParisInventoryPrivate::AddClassesOfHarvest(Paths);
	ACoopParisEnemyController::AddClasses(Paths);
	CoopParisInventoryPrivate::AddClassesOf(*UCoopParisData::Load(), Paths);
	return Paths;
}
