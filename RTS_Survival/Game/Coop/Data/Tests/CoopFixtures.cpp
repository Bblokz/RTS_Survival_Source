#include "CoopFixtures.h"

#if !UE_BUILD_SHIPPING
#include "RTS_Survival/Missions/Berlin/Reichstag/BerlinReichstagWaveData.h"
#include "RTS_Survival/Enemy/BattalionMuster/EnemyBattalionMusterData.h"
#include "RTS_Survival/Enemy/AirSortie/EnemyRunwaySortieData.h"
#include "RTS_Survival/Missions/MissionClasses/SovietCounterattackMission/SovietCounterattackSettings.h"

namespace CoopFixtures
{
	static FCoopPick Make(const FString& Type)
	{
		FCoopPick Result;
		Result.Type = Type;
		return Result;
	}

	static FCoopSlot& Add(FCoopRecipe& Recipe, const int32 Count, const FString& Type = FString())
	{
		FCoopSlot& Slot = Recipe.Slots.AddDefaulted_GetRef();
		Slot.Count = Slot.Maximum = Count;
		if (not Type.IsEmpty())
		{
			Slot.Options.Add(Make(Type));
		}
		return Slot;
	}

	FCoopRecipe Reichstag(const ERTSGameDifficulty Difficulty)
	{
		FCoopRecipe Recipe;
		Recipe.Source = TEXT("RT_AttackWaves");
		Recipe.Group = ECoopGroup::Attack;
		Recipe.Difficulty = Difficulty;
		const auto& Entries = GetDefault<UBerlinReichstagWaveData>()->GetWaveUnitsForDifficulty(Difficulty);
		for (const FEnemyWaveSpawnerUnitEntry& Entry : Entries)
		{
			FCoopSlot& Slot = Add(Recipe, Entry.Count);
			for (const FEnemyPlacementUnit& Unit : Entry.UnitOptions)
			{
				Slot.Options.Add(Make(Unit.Kind == EEnemyPlacementUnitKind::Squad
					? StaticEnum<ESquadSubtype>()->GetNameStringByValue(static_cast<int64>(Unit.SquadSubtype))
					: StaticEnum<ETankSubtype>()->GetNameStringByValue(static_cast<int64>(Unit.VehicleSubtype))));
			}
		}
		return Recipe;
	}

	FCoopRecipe Patrol(const bool bAir)
	{
		FCoopRecipe Recipe;
		Recipe.Group = bAir ? ECoopGroup::Pad : ECoopGroup::Patrol;
		Recipe.Source = bAir ? TEXT("AirPatrol_South") : TEXT("BerlinPatrol_Central");
		Add(Recipe, 2, TEXT("Squad_Rus_Okhotnik"));
		if (bAir)
		{
			Add(Recipe, 1, TEXT("Squad_Rus_HazmatBazooka"));
		}
		Add(Recipe, 2, TEXT("Tank_BT7"));
		Add(Recipe, 1, TEXT("Tank_T34_76"));
		return Recipe;
	}

	FCoopRecipe Sortie(const ERTSGameDifficulty Difficulty)
	{
		FCoopRecipe Recipe;
		Recipe.Group = ECoopGroup::Strike;
		Recipe.Source = TEXT("BLV_SturmovikSorties");
		Recipe.Difficulty = Difficulty;
		const auto& Level = GetDefault<UEnemyRunwaySortieData>()->GetLevelForDifficulty(Difficulty);
		Add(Recipe, Level.AircraftCount, TEXT("Aircraft_Sturmovic"));
		return Recipe;
	}

	FCoopRecipe Random(const ECoopGroup Group, const ERTSGameDifficulty Difficulty)
	{
		FCoopRecipe Recipe;
		Recipe.Group = Group;
		Recipe.Difficulty = Difficulty;
		if (Group == ECoopGroup::Muster)
		{
			Recipe.Source = TEXT("RT_HeavyTankBattalion");
			const auto& Level = GetDefault<UEnemyBattalionMusterData>()->GetLevelForDifficulty(Difficulty);
			FCoopSlot& Slot = Add(Recipe, Level.MaxUnits);
			for (const FEnemyPlacementUnit& Option : Level.UnitOptions)
			{
				Slot.Options.Add(Make(StaticEnum<ETankSubtype>()->GetNameStringByValue(static_cast<int64>(Option.VehicleSubtype))));
			}
			return Recipe;
		}
		Recipe.Source = TEXT("RY_Rail_Main");
		const auto& Level = GetDefault<USovietCounterattackSettings>()->GetDifficultySettings(Difficulty);
		Recipe.Waves = Level.WaveCount;
		FCoopSlot& Slot = Add(Recipe, Level.MinUnitsFirstWave);
		Slot.Maximum = Level.MaxUnitsFirstWave;
		Slot.Growth = Level.UnitsAddedPerWave;
		for (const ETankSubtype Tank : Level.TankTypes)
		{
			Slot.Options.Add(Make(StaticEnum<ETankSubtype>()->GetNameStringByValue(static_cast<int64>(Tank))));
		}
		for (const ESquadSubtype Squad : Level.SquadTypes)
		{
			Slot.Options.Add(Make(StaticEnum<ESquadSubtype>()->GetNameStringByValue(static_cast<int64>(Squad))));
		}
		if (Difficulty >= ERTSGameDifficulty::Hard)
		{
			Recipe.Boss.Type = Difficulty == ERTSGameDifficulty::Hard ? TEXT("Tank_IS_1") : TEXT("Tank_IS_2");
		}
		return Recipe;
	}
}
#endif
