// Copyright (C) Bas Blokzijl - All rights reserved.

// RTS.Missions.SovietCounterattack.LastWaveTank: the extra heavy tank of the counterattack's last (rail) wave
// (USovietCounterattackSettings::LastWaveTank). The rule (only the last wave, per difficulty, nothing by default) and
// Berlin's data: an IS-1 (Soviet HEAT version) on Hard only, an IS-2 (Soviet version) on Brutal and Ironman, none on
// New To RTS and Normal, every unit of a wave by train, and a minimap marker of its own.

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Engine/StaticMesh.h"
#include "RTS_Survival/Missions/MissionClasses/SovietCounterattackMission/SovietCounterattackSettings.h"
#include "RTS_Survival/Missions/MissionProps/SovietCargoTrain/SovietCargoTrain.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "UObject/Package.h"

namespace SovietCounterattackLastWaveTankTestsPrivate
{
	constexpr EAutomationTestFlags TestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr int32 TestWaveCount = 4;

	const TCHAR* const BerlinResponseForcePath =
		TEXT("/Game/RTS_Survival/Blueprints/Missions/GerCampaign/Berlin/DataAssets/DA_Berlin_ResponseForce."
			"DA_Berlin_ResponseForce");
	const TCHAR* const SovietIS1Path =
		TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Rus_Heavy/IS-1And-2/"
			"Rus_Vehicle_IS-1_Soviet.Rus_Vehicle_IS-1_Soviet_C");
	const TCHAR* const SovietIS2Path =
		TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Rus_Heavy/IS-1And-2/"
			"Rus_Vehicle_IS-2_Soviet.Rus_Vehicle_IS-2_Soviet_C");

	const ERTSGameDifficulty AllDifficulties[] = {
		ERTSGameDifficulty::NewToRTS, ERTSGameDifficulty::Normal, ERTSGameDifficulty::Hard,
		ERTSGameDifficulty::Brutal, ERTSGameDifficulty::Ironman
	};

	FString GetDifficultyName(const ERTSGameDifficulty Difficulty)
	{
		return UEnum::GetValueAsString(Difficulty);
	}

	TSoftClassPtr<ATankMaster> MakeSoftTankClass(const TCHAR* const Path)
	{
		return TSoftClassPtr<ATankMaster>(FSoftObjectPath(Path));
	}

	/** @return The class the Berlin owner asked for on a difficulty; null where no extra tank comes. */
	TSoftClassPtr<ATankMaster> GetExpectedBerlinTank(const ERTSGameDifficulty Difficulty)
	{
		switch (Difficulty)
		{
		case ERTSGameDifficulty::Hard:
			return MakeSoftTankClass(SovietIS1Path);
		case ERTSGameDifficulty::Brutal:
		case ERTSGameDifficulty::Ironman:
			return MakeSoftTankClass(SovietIS2Path);
		default:
			return nullptr;
		}
	}

	/** Settings with the Berlin pattern on fake class paths, so the rule is tested without loading assets. */
	USovietCounterattackSettings* MakeTestSettings()
	{
		USovietCounterattackSettings* const Settings = NewObject<USovietCounterattackSettings>(GetTransientPackage());
		Settings->LastWaveTank.HardTankClass = MakeSoftTankClass(TEXT("/Game/Test/IS1.IS1_C"));
		Settings->LastWaveTank.BrutalTankClass = MakeSoftTankClass(TEXT("/Game/Test/IS2.IS2_C"));
		Settings->LastWaveTank.IronmanTankClass = MakeSoftTankClass(TEXT("/Game/Test/IS2.IS2_C"));
		return Settings;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSovietCounterattackLastWaveTankOnlyLastWaveTest,
                                 "RTS.Missions.SovietCounterattack.LastWaveTank.OnlyTheLastWaveBringsIt",
                                 SovietCounterattackLastWaveTankTestsPrivate::TestFlags)

bool FSovietCounterattackLastWaveTankOnlyLastWaveTest::RunTest(const FString& Parameters)
{
	using namespace SovietCounterattackLastWaveTankTestsPrivate;
	const USovietCounterattackSettings* const Settings = MakeTestSettings();
	for (int32 WaveNumber = 1; WaveNumber < TestWaveCount; ++WaveNumber)
	{
		TestTrue(FString::Printf(TEXT("Hard wave %d of %d brings none"), WaveNumber, TestWaveCount),
		         Settings->GetLastWaveTankClass(ERTSGameDifficulty::Hard, WaveNumber, TestWaveCount).IsNull());
	}
	TestEqual(TEXT("Hard last wave brings the Hard tank"),
	          Settings->GetLastWaveTankClass(ERTSGameDifficulty::Hard, TestWaveCount, TestWaveCount).ToString(),
	          FString(TEXT("/Game/Test/IS1.IS1_C")));
	TestEqual(TEXT("Brutal last wave brings the Brutal tank"),
	          Settings->GetLastWaveTankClass(ERTSGameDifficulty::Brutal, TestWaveCount, TestWaveCount).ToString(),
	          FString(TEXT("/Game/Test/IS2.IS2_C")));
	TestEqual(TEXT("Ironman last wave brings the Ironman tank"),
	          Settings->GetLastWaveTankClass(ERTSGameDifficulty::Ironman, TestWaveCount, TestWaveCount).ToString(),
	          FString(TEXT("/Game/Test/IS2.IS2_C")));
	TestTrue(TEXT("Normal last wave brings none"),
	         Settings->GetLastWaveTankClass(ERTSGameDifficulty::Normal, TestWaveCount, TestWaveCount).IsNull());
	TestTrue(TEXT("New To RTS last wave brings none"),
	         Settings->GetLastWaveTankClass(ERTSGameDifficulty::NewToRTS, TestWaveCount, TestWaveCount).IsNull());
	TestTrue(TEXT("a wave past the last brings none"),
	         Settings->GetLastWaveTankClass(ERTSGameDifficulty::Hard, TestWaveCount + 1, TestWaveCount).IsNull());
	TestTrue(TEXT("no waves: none"), Settings->GetLastWaveTankClass(ERTSGameDifficulty::Hard, 0, 0).IsNull());
	TestEqual(TEXT("a single wave is the last wave"),
	          Settings->GetLastWaveTankClass(ERTSGameDifficulty::Hard, 1, 1).ToString(),
	          FString(TEXT("/Game/Test/IS1.IS1_C")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSovietCounterattackLastWaveTankDefaultsTest,
                                 "RTS.Missions.SovietCounterattack.LastWaveTank.DefaultsBringNothing",
                                 SovietCounterattackLastWaveTankTestsPrivate::TestFlags)

bool FSovietCounterattackLastWaveTankDefaultsTest::RunTest(const FString& Parameters)
{
	using namespace SovietCounterattackLastWaveTankTestsPrivate;
	// Other maps (the Intro) keep their counterattack unchanged.
	const USovietCounterattackSettings* const Settings = GetDefault<USovietCounterattackSettings>();
	for (const ERTSGameDifficulty Difficulty : AllDifficulties)
	{
		TestTrue(FString::Printf(TEXT("%s: no extra tank by default"), *GetDifficultyName(Difficulty)),
		         Settings->GetLastWaveTankClass(Difficulty, TestWaveCount, TestWaveCount).IsNull());
	}
	TestEqual(TEXT("default marker is the boss icon"), static_cast<int32>(Settings->LastWaveTank.MarkerIcon),
	          static_cast<int32>(EMinimapIconType::EnemyBoss));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSovietCounterattackLastWaveTankBerlinTest,
                                 "RTS.Missions.SovietCounterattack.LastWaveTank.BerlinResponseForce",
                                 SovietCounterattackLastWaveTankTestsPrivate::TestFlags)

bool FSovietCounterattackLastWaveTankBerlinTest::RunTest(const FString& Parameters)
{
	using namespace SovietCounterattackLastWaveTankTestsPrivate;
	const USovietCounterattackSettings* const Settings = LoadObject<USovietCounterattackSettings>(
		nullptr, BerlinResponseForcePath);
	if (not TestNotNull(TEXT("DA_Berlin_ResponseForce loads"), Settings))
	{
		return false;
	}
	// The last wave is a rail wave: every unit of a wave rides the train.
	TestTrue(TEXT("every unit comes by train"), Settings->Spawns.bAllUnitsByTrain);
	TestNotNull(TEXT("a train class is set"), Settings->Train.TrainClass.Get());
	TestTrue(TEXT("the train has a path"), Settings->Train.PathPoints.Num() >= 2);
	TestNotEqual(TEXT("the extra tank has a minimap marker"), static_cast<int32>(Settings->LastWaveTank.MarkerIcon),
	             static_cast<int32>(EMinimapIconType::None));
	TestNotNull(TEXT("the extra tank has a flatcar mesh"), Settings->LastWaveTank.CargoMesh.Get());

	for (const ERTSGameDifficulty Difficulty : AllDifficulties)
	{
		const FString Name = GetDifficultyName(Difficulty);
		const int32 WaveCount = Settings->GetDifficultySettings(Difficulty).WaveCount;
		const TSoftClassPtr<ATankMaster> Expected = GetExpectedBerlinTank(Difficulty);
		const TSoftClassPtr<ATankMaster> OnLastWave = Settings->GetLastWaveTankClass(Difficulty, WaveCount, WaveCount);
		TestTrue(Name + TEXT(": has waves"), WaveCount > 0);
		TestEqual(Name + TEXT(": last wave tank"), OnLastWave.ToString(), Expected.ToString());
		if (WaveCount > 1)
		{
			TestTrue(Name + TEXT(": the wave before the last brings none"),
			         Settings->GetLastWaveTankClass(Difficulty, WaveCount - 1, WaveCount).IsNull());
		}
		if (Expected.IsNull())
		{
			continue;
		}
		const UClass* const TankClass = OnLastWave.LoadSynchronous();
		TestTrue(Name + TEXT(": the class loads and is a tank"),
		         TankClass != nullptr && TankClass->IsChildOf(ATankMaster::StaticClass()));
	}
	return true;
}

#endif
