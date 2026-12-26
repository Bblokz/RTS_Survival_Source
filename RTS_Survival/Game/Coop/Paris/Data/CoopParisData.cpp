// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CoopParisData.h"

#include "RTS_Survival/Game/Coop/Paris/CoopParisEngine.h"

#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace CoopParisDataPrivate
{
	const TCHAR* const AssetPath =
		TEXT("/Game/RTS_Survival/Blueprints/Missions/COOP/Coop_Paris/DataAssets/DA_CoopParis.DA_CoopParis");
	const TCHAR* const BurrowersPath =
		TEXT("/Game/RTS_Survival/Blueprints/Squads/Ger/Burrowers/Squad_Ger_Burrowers.Squad_Ger_Burrowers_C");

	FCoopParisLevel MakeLevel(const float FrontCmPerSecond, const float Income, const int32 Army, const float Strength,
	                          const float Pauses)
	{
		FCoopParisLevel Level;
		Level.FrontCmPerSecond = FrontCmPerSecond;
		Level.SovietIncome = Income;
		Level.SovietArmyLimit = Army;
		Level.SovietStrength = Strength;
		Level.SovietPauses = Pauses;
		return Level;
	}
}

UCoopParisData::UCoopParisData()
{
	using namespace CoopParisDataPrivate;
	// Front speeds are those of Docs/Environment/ParisPurpleDeath.md.
	Levels.Add(ERTSGameDifficulty::NewToRTS, MakeLevel(40.f, 0.7f, 26, 0.7f, 1.3f));
	Levels.Add(ERTSGameDifficulty::Normal, MakeLevel(50.f, 1.f, 36, 1.f, 1.f));
	Levels.Add(ERTSGameDifficulty::Hard, MakeLevel(55.f, 1.25f, 44, 1.2f, 0.85f));
	Levels.Add(ERTSGameDifficulty::Brutal, MakeLevel(60.f, 1.5f, 52, 1.4f, 0.75f));
	Levels.Add(ERTSGameDifficulty::Ironman, MakeLevel(60.f, 1.6f, 56, 1.5f, 0.65f));
	BurrowerSquad = TSoftClassPtr<ASquadController>(FSoftObjectPath(BurrowersPath));
}

UCoopParisData* UCoopParisData::Load()
{
	if (UCoopParisData* const Data = LoadObject<UCoopParisData>(nullptr, CoopParisDataPrivate::AssetPath))
	{
		return Data;
	}
	RTSFunctionLibrary::ReportError(TEXT("Coop Paris: DA_CoopParis is missing, the match uses its built-in numbers."));
	return GetMutableDefault<UCoopParisData>();
}

const FCoopParisLevel& UCoopParisData::GetLevel(const ERTSGameDifficulty Difficulty) const
{
	const FCoopParisLevel* const Level = Levels.Find(Difficulty);
	return Level ? *Level : M_Fallback;
}
