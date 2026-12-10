// Copyright (C) Bas Blokzijl - All rights reserved.

#include "EnemyBattalionMusterData.h"

namespace EnemyBattalionMusterDataPrivate
{
	TArray<FEnemyPlacementUnit> MakeVehicles(const TArray<ETankSubtype>& Subtypes)
	{
		TArray<FEnemyPlacementUnit> Units;
		for (const ETankSubtype Subtype : Subtypes)
		{
			Units.Add(FEnemyPlacementUnit::MakeVehicle(Subtype));
		}
		return Units;
	}

	FEnemyBattalionMusterLevel MakeLevel(const float SecondsPerAddedUnit, const TArray<ETankSubtype>& Subtypes,
	                                     const int32 MaxUnits)
	{
		FEnemyBattalionMusterLevel Level;
		Level.SecondsPerAddedUnit = SecondsPerAddedUnit;
		Level.UnitOptions = MakeVehicles(Subtypes);
		Level.MaxUnits = MaxUnits;
		return Level;
	}
}

UEnemyBattalionMusterData::UEnemyBattalionMusterData()
{
	using namespace EnemyBattalionMusterDataPrivate;
	// Owner's Berlin heavy tank battalion (2026-12-09). "KV L11" = Tank_KV_1 (Rus_Vehicle_KV-1_L11).
	NewToRTS = MakeLevel(110.f, {ETankSubtype::Tank_KV_1, ETankSubtype::Tank_T28}, 6);
	Normal = MakeLevel(90.f, {ETankSubtype::Tank_KV_1, ETankSubtype::Tank_T28, ETankSubtype::Tank_KV_2}, 8);
	Hard = MakeLevel(70.f, {ETankSubtype::Tank_KV_1, ETankSubtype::Tank_IS_1, ETankSubtype::Tank_KV_2}, 10);
	Brutal = MakeLevel(60.f, {
		                   ETankSubtype::Tank_KV_1, ETankSubtype::Tank_IS_1, ETankSubtype::Tank_KV_2,
		                   ETankSubtype::Tank_KV3
	                   }, 13);
}

const FEnemyBattalionMusterLevel& UEnemyBattalionMusterData::GetLevelForDifficulty(
	const ERTSGameDifficulty Difficulty) const
{
	switch (Difficulty)
	{
	case ERTSGameDifficulty::NewToRTS:
		return NewToRTS;
	case ERTSGameDifficulty::Hard:
		return Hard;
	case ERTSGameDifficulty::Brutal:
	case ERTSGameDifficulty::Ironman:
		return Brutal;
	default:
		return Normal;
	}
}
