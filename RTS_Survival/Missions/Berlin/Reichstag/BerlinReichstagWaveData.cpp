// Copyright (C) Bas Blokzijl - All rights reserved.

#include "BerlinReichstagWaveData.h"

#include "RTS_Survival/Enemy/EnemyWaves/WaveSpawner/EnemyWaveSpawner.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace BerlinReichstagWaveDataPrivate
{
	FEnemyWaveSpawnerUnitEntry MakeVehicles(const ETankSubtype Subtype, const int32 Count)
	{
		FEnemyWaveSpawnerUnitEntry Entry;
		Entry.UnitOptions.Add(FEnemyPlacementUnit::MakeVehicle(Subtype));
		Entry.Count = Count;
		return Entry;
	}

	FEnemyWaveSpawnerUnitEntry MakeSquads(const ESquadSubtype Subtype, const int32 Count)
	{
		FEnemyWaveSpawnerUnitEntry Entry;
		Entry.UnitOptions.Add(FEnemyPlacementUnit::MakeSquad(Subtype));
		Entry.Count = Count;
		return Entry;
	}
}

UBerlinReichstagWaveData::UBerlinReichstagWaveData()
{
	using namespace BerlinReichstagWaveDataPrivate;
	// Owner's starting lists (2026-11-30). "PTRS squad" = Squad_Rus_Okhotnik as in the Berlin patrols; there is no
	// BT-5 in the game, so the BT-7 stands in; "KV-1 L11" = Tank_KV_1 (Rus_Vehicle_KV-1_L11).
	const FEnemyWaveSpawnerUnitEntry ThreePTRS = MakeSquads(ESquadSubtype::Squad_Rus_Okhotnik, 3);
	const FEnemyWaveSpawnerUnitEntry TwoHazmatBazooka = MakeSquads(ESquadSubtype::Squad_Rus_HazmatBazooka, 2);
	NewToRTS.WaveUnits = {
		ThreePTRS, TwoHazmatBazooka, MakeVehicles(ETankSubtype::Tank_T26, 3), MakeVehicles(ETankSubtype::Tank_BT7, 3)
	};
	Normal.WaveUnits = {
		ThreePTRS, TwoHazmatBazooka, MakeVehicles(ETankSubtype::Tank_T34_76, 3),
		MakeVehicles(ETankSubtype::Tank_SU_76, 2)
	};
	Hard.WaveUnits = {
		ThreePTRS, TwoHazmatBazooka, MakeVehicles(ETankSubtype::Tank_T34_76, 3),
		MakeVehicles(ETankSubtype::Tank_T34_85, 2)
	};
	Brutal.WaveUnits = {
		ThreePTRS, MakeSquads(ESquadSubtype::Squad_Rus_HazmatBazooka, 4), MakeVehicles(ETankSubtype::Tank_T34_85, 3),
		MakeVehicles(ETankSubtype::Tank_KV_1, 2), MakeVehicles(ETankSubtype::Tank_KV_2, 2)
	};
}

const TArray<FEnemyWaveSpawnerUnitEntry>& UBerlinReichstagWaveData::GetWaveUnitsForDifficulty(
	const ERTSGameDifficulty Difficulty) const
{
	switch (Difficulty)
	{
	case ERTSGameDifficulty::NewToRTS:
		return NewToRTS.WaveUnits;
	case ERTSGameDifficulty::Hard:
		return Hard.WaveUnits;
	case ERTSGameDifficulty::Brutal:
	case ERTSGameDifficulty::Ironman:
		return Brutal.WaveUnits;
	default:
		return Normal.WaveUnits;
	}
}

bool UBerlinReichstagWaveData::StartReichstagAttackWaves(const UObject* WorldContextObject,
                                                         UBerlinReichstagWaveData* WaveData,
                                                         const ERTSGameDifficulty Difficulty)
{
	if (not IsValid(WaveData))
	{
		RTSFunctionLibrary::ReportError("StartReichstagAttackWaves: no wave data asset; the Reichstag sends no waves.");
		return false;
	}
	AEnemyWaveSpawner* Spawner = AEnemyWaveSpawner::FindEnemyWaveSpawner(WorldContextObject, WaveData->SpawnerId);
	if (not IsValid(Spawner))
	{
		return false;
	}
	const TArray<FEnemyWaveSpawnerUnitEntry>& WaveUnits = WaveData->GetWaveUnitsForDifficulty(Difficulty);
	if (WaveUnits.IsEmpty())
	{
		RTSFunctionLibrary::ReportError("StartReichstagAttackWaves: " + WaveData->GetName() + " has no units for "
			+ UEnum::GetValueAsString(Difficulty) + ".");
		return false;
	}
	// A full list per difficulty: everything goes in BaseUnits, so the spawner's difficulty extras add nothing.
	FEnemyWaveSpawnerUnits Units;
	Units.BaseUnits = WaveUnits;
	Spawner->SetUnits(Units);

	FEnemyWaveSpawnerTiming Timing;
	Timing.bStartOnBeginPlay = false;
	Timing.FirstWaveDelay = WaveData->FirstWaveDelaySeconds;
	Timing.Repeat = EEnemyWaveSpawnerRepeat::Infinite;
	Timing.WaveInterval = WaveData->WaveIntervalSeconds;
	Timing.IntervalVarianceFraction = WaveData->IntervalVarianceFraction;
	// Mission waves must not come up short because patrols or other waves hold the shared supply.
	Timing.bAddsOwnWaveSupply = true;
	Spawner->SetTiming(Timing);
	Spawner->StartSpawner();
	UE_LOG(LogTemp, Display, TEXT("RT_WAVES started on %s: %d unit entries, first in %.0f s, every %.0f s +/- %.0f%%"),
	       *Spawner->GetName(), WaveUnits.Num(), Timing.FirstWaveDelay, Timing.WaveInterval,
	       Timing.IntervalVarianceFraction * 100.f);
	return true;
}
