// Copyright (C) Bas Blokzijl - All rights reserved.

// Attack on the list of what both PCs load before a co-op match. SLOW the first time: the list itself loads the units of the arrival.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "GameFramework/Actor.h"
#include "RTS_Survival/Enemy/EnemyDirector/EnemyDirector.h"
#include "RTS_Survival/Enemy/EnemyDirector/EnemyDirectorUnitOverridesDataAsset.h"
#include "RTS_Survival/Enemy/EnemyDirector/EnemyDirectorUnitOverrideSettings.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingOptions/TrainingOptions.h"
#include "RTS_Survival/WorldBuilder/Coop/WorldBuilderCoopDirector.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"

namespace WorldBuilderAttack5ClassesPrivate
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	/** @return The units that only the Director of Forge has. */
	TArray<FString> ListForge()
	{
		TArray<FString> Paths;
		const FEnemyDirectorUnitOverrides* const Forge =
			UEnemyDirectorUnitOverrideSettings::FindDirectorUnitOverrides(EEnemyDirector::DirectorOfForge);
		if (not Forge)
		{
			return Paths;
		}
		TMap<FTrainingOption, TSoftClassPtr<AActor>> Classes;
		Forge->CollectUnitClasses(Classes);
		for (const TPair<FTrainingOption, TSoftClassPtr<AActor>>& Class : Classes)
		{
			Paths.AddUnique(Class.Value.ToSoftObjectPath().ToString());
		}
		return Paths;
	}

	/** @return The units of the Director of Forge that a match on such a map can train, but does not load before it starts. */
	TArray<FString> ListMissing(const EWorldBuilderMapType Type, const TArray<FString>& Forge)
	{
		FWorldBuilderDocument Map;
		Map.Header.Type = Type;
		Map.Mission.EnemyAI.bHasBase = true;
		Map.Mission.EnemyAI.bIsForge = true;
		const TSet<FString> Loaded(UWorldBuilderCoopDirector::ListClasses(Map));
		return Forge.FilterByPredicate([&Loaded](const FString& Path) { return not Loaded.Contains(Path); });
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack5ForgeTest, "RTS.WorldBuilder.Attack5.CoopEnemyOfForgeIsLoadedBefore",
	WorldBuilderAttack5ClassesPrivate::Flags)

/** In a skirmish the lobby can choose this director; on a co-op map the map does, with the button in the Enemy AI panel. */
bool FWorldBuilderAttack5ForgeTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack5ClassesPrivate;
	const TArray<FString> Forge = ListForge();
	if (not TestTrue(TEXT("The Director of Forge has units of its own"), not Forge.IsEmpty()))
	{
		return false;
	}
	const TArray<FString> Skirmish = ListMissing(EWorldBuilderMapType::Skirmish, Forge);
	TestEqual(TEXT("Units of Forge that a skirmish does not load before the match"), Skirmish.Num(), 0);
	const TArray<FString> Coop = ListMissing(EWorldBuilderMapType::Coop, Forge);
	TestTrue(FString::Printf(TEXT("A co-op map whose enemy is the Director of Forge does not load %d of its %d units before the match, such as %s"),
	                         Coop.Num(), Forge.Num(), Coop.IsEmpty() ? TEXT("") : *Coop[0]), Coop.IsEmpty());
	return true;
}

#endif
