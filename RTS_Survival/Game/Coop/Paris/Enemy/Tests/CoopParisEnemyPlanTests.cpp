// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "RTS_Survival/Game/Coop/Paris/CoopParisEngine.h"

#include "AI/Navigation/NavigationTypes.h"
#include "Sound/SoundAttenuation.h"
#include "RTS_Survival/Game/Coop/Paris/Enemy/CoopParisCrownKeeper.h"
#include "RTS_Survival/Game/Coop/Paris/Enemy/CoopParisEnemyController.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingOptions/TrainingOptions.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"

namespace CoopParisEnemyPlanTestsPrivate
{
	constexpr auto Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	const uint8 Tower = CoopParis::Bit(ECoopParisCrown::Tower);
	const uint8 Arc = CoopParis::Bit(ECoopParisCrown::Arc);
	const uint8 Invalides = CoopParis::Bit(ECoopParisCrown::Invalides);

	/** The layout of Coop_Paris. */
	FCoopParisEnemyPlaces MakePlaces()
	{
		FCoopParisEnemyPlaces Places;
		Places.Crowns[0] = FVector(-4300, -4900, 0);
		Places.Crowns[1] = FVector(14000, 4000, 0);
		Places.Crowns[2] = FVector(-13500, 8000, 0);
		Places.Nests[0] = FVector(-9000, -10300, 0);
		Places.Nests[1] = FVector(16200, -2700, 0);
		Places.Nests[2] = FVector(-16200, 1600, 0);
		Places.Base = FVector(8500, -28500, 0);
		Places.NestReachCm = 9000.f;
		return Places;
	}

	FCoopParisEnemyView MakeView(const int32 PlayerCrowns, const int32 NestsOpened)
	{
		FCoopParisEnemyView View;
		View.PlayerCrowns = PlayerCrowns;
		View.NestsOpened = NestsOpened;
		return View;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopParisEnemyPaceTest, "RTS.Coop.Paris.Enemy.Pace", CoopParisEnemyPlanTestsPrivate::Flags)
bool FCoopParisEnemyPaceTest::RunTest(const FString&)
{
	using namespace CoopParisEnemyPlanTestsPrivate;
	// The asset of the map, not the class defaults: an old saved copy of the levels would lack these numbers.
	const UCoopParisData* const Data = UCoopParisData::Load();
	if (not TestNotNull(TEXT("data"), Data))
	{
		return false;
	}
	FCoopParisEnemyPace Easier;
	for (const ERTSGameDifficulty Difficulty : {ERTSGameDifficulty::NewToRTS, ERTSGameDifficulty::Normal,
	                                            ERTSGameDifficulty::Hard, ERTSGameDifficulty::Brutal, ERTSGameDifficulty::Ironman})
	{
		const FCoopParisLevel& Level = Data->GetLevel(Difficulty);
		const FCoopParisEnemyPace Full = FCoopParisEnemyPlan::MakePace(Data->Soviets, Level, MakeView(2, 0));
		TestTrue(TEXT("harder: never fewer units"), Full.GroupSize >= Easier.GroupSize && Full.RaidSize >= Easier.RaidSize
		         && Full.HomeGarrison >= Easier.HomeGarrison && Full.TowerGarrison >= Easier.TowerGarrison);
		TestTrue(TEXT("harder: shorter waits"), Easier.CounterattackSeconds <= 0.f || Full.CounterattackSeconds < Easier.CounterattackSeconds);
		TestTrue(TEXT("the Tower is held best"), Full.TowerGarrison > Full.HomeGarrison);
		Easier = Full;

		const FCoopParisEnemyPace Eased = FCoopParisEnemyPlan::MakePace(Data->Soviets, Level, MakeView(1, 0));
		TestTrue(TEXT("one crown: smaller groups"), Eased.GroupSize < Full.GroupSize);
		TestTrue(TEXT("one crown: slower"), Eased.CounterattackSeconds > Full.CounterattackSeconds);
		TestTrue(TEXT("one crown: smaller army"), Eased.ArmyLimit < Full.ArmyLimit);
		TestEqual(TEXT("raids treat both players alike and stay"), Eased.RaidSize, Full.RaidSize);

		const FCoopParisEnemyPace TwoNests = FCoopParisEnemyPlan::MakePace(Data->Soviets, Level, MakeView(2, 2));
		const FCoopParisEnemyPace LastStand = FCoopParisEnemyPlan::MakePace(Data->Soviets, Level, MakeView(2, 3));
		TestTrue(TEXT("open nests bring bigger groups"), TwoNests.GroupSize > Full.GroupSize);
		TestTrue(TEXT("after the last one they run short of men"), LastStand.GroupSize < TwoNests.GroupSize);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopParisEnemyPaceEdgesTest, "RTS.Coop.Paris.Enemy.PaceEdges", CoopParisEnemyPlanTestsPrivate::Flags)
bool FCoopParisEnemyPaceEdgesTest::RunTest(const FString&)
{
	using namespace CoopParisEnemyPlanTestsPrivate;
	FCoopParisSovietNumbers Numbers;
	Numbers.LastCounterattack = 1;
	Numbers.HomeGarrison = 0;
	FCoopParisLevel Level;
	Level.SovietStrength = 0.1f;
	Level.SovietArmyLimit = 1;
	const FCoopParisEnemyPace Tiny = FCoopParisEnemyPlan::MakePace(Numbers, Level, MakeView(0, 3));
	TestEqual(TEXT("a group of one stays one"), Tiny.GroupSize, 1);
	TestEqual(TEXT("no garrison stays none"), Tiny.HomeGarrison, 0);
	TestEqual(TEXT("the army never becomes unlimited"), Tiny.ArmyLimit, 1);
	TestEqual(TEXT("a full group first"), FCoopParisEnemyPlan::GetSmallestGroup(5, 0.0), 5);
	TestEqual(TEXT("then half of it"), FCoopParisEnemyPlan::GetSmallestGroup(5, 60.0), 3);
	TestEqual(TEXT("never nobody"), FCoopParisEnemyPlan::GetSmallestGroup(1, 60.0), 1);
	TestTrue(TEXT("a tank leads every attack"), FCoopParisEnemyPlan::GetAttackOption(0).UnitType == EAllUnitType::UNType_Tank);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopParisEnemyTargetTest, "RTS.Coop.Paris.Enemy.Target", CoopParisEnemyPlanTestsPrivate::Flags)
bool FCoopParisEnemyTargetTest::RunTest(const FString&)
{
	using namespace CoopParisEnemyPlanTestsPrivate;
	const FCoopParisEnemyPlaces Places = MakePlaces();
	const int32 None[CoopParis::CrownCount] = {};
	const int32 TowerTried[CoopParis::CrownCount] = {1, 0, 0};
	const int32 ArcTried[CoopParis::CrownCount] = {1, 1, 0};
	FCoopParisEnemyView View;
	TestFalse(TEXT("all crowns Soviet: no target"), FCoopParisEnemyPlan::PickTarget(View, 0, None, Places).IsSet());

	View.SovietFlags = 0;
	View.PlayerFlags = Arc | Invalides;
	TestTrue(TEXT("a neutral crown counts, nearest first"),
	         FCoopParisEnemyPlan::PickTarget(View, 0, None, Places) == ECoopParisCrown::Tower);
	TestTrue(TEXT("one group per crown"),
	         FCoopParisEnemyPlan::PickTarget(View, Tower, None, Places) == ECoopParisCrown::Arc);
	TestTrue(TEXT("then the crown that was attacked least"),
	         FCoopParisEnemyPlan::PickTarget(View, 0, TowerTried, Places) == ECoopParisCrown::Arc);
	TestTrue(TEXT("so both players get their share"),
	         FCoopParisEnemyPlan::PickTarget(View, 0, ArcTried, Places) == ECoopParisCrown::Invalides);

	View.Nests = Tower;
	TestTrue(TEXT("a crown without a nest first"),
	         FCoopParisEnemyPlan::PickTarget(View, 0, None, Places) == ECoopParisCrown::Arc);
	View.SovietFlags = Arc | Invalides;
	TestTrue(TEXT("the one with a nest when it is the only one"),
	         FCoopParisEnemyPlan::PickTarget(View, 0, None, Places) == ECoopParisCrown::Tower);
	View.Swallowed = Tower;
	TestFalse(TEXT("never a swallowed crown"), FCoopParisEnemyPlan::PickTarget(View, 0, None, Places).IsSet());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopParisEnemySparedTest, "RTS.Coop.Paris.Enemy.SparedCrown", CoopParisEnemyPlanTestsPrivate::Flags)
bool FCoopParisEnemySparedTest::RunTest(const FString&)
{
	using namespace CoopParisEnemyPlanTestsPrivate;
	const FCoopParisEnemyPlaces Places = MakePlaces();
	const int32 None[CoopParis::CrownCount] = {};
	FCoopParisEnemyView View;
	View.SovietFlags = Tower | Arc;
	View.PlayerFlags = Invalides;
	TestFalse(TEXT("nothing is spared before the hold falls"), FCoopParisEnemyPlan::GetSparedCrown(View).IsSet());
	TestTrue(TEXT("so the first crown is attacked"), FCoopParisEnemyPlan::PickTarget(View, 0, None, Places) == ECoopParisCrown::Invalides);

	View.bHasHoldFallen = true;
	TestTrue(TEXT("the last crown is spared"), FCoopParisEnemyPlan::GetSparedCrown(View) == ECoopParisCrown::Invalides);
	TestFalse(TEXT("and no target is left"), FCoopParisEnemyPlan::PickTarget(View, 0, None, Places).IsSet());
	View.SovietFlags = Arc;
	TestTrue(TEXT("a crown of nobody is still taken"), FCoopParisEnemyPlan::PickTarget(View, 0, None, Places) == ECoopParisCrown::Tower);

	View.SovietFlags = Tower;
	View.PlayerFlags = Arc | Invalides;
	TestFalse(TEXT("two crowns: none is spared"), FCoopParisEnemyPlan::GetSparedCrown(View).IsSet());
	TestTrue(TEXT("two crowns: one is attacked"), FCoopParisEnemyPlan::PickTarget(View, 0, None, Places).IsSet());
	View.Swallowed = Invalides;
	TestTrue(TEXT("an overgrown crown does not count"), FCoopParisEnemyPlan::GetSparedCrown(View) == ECoopParisCrown::Arc);
	View.Swallowed = Arc | Invalides;
	TestFalse(TEXT("no crown that counts: nothing to spare"), FCoopParisEnemyPlan::GetSparedCrown(View).IsSet());

	TestEqual(TEXT("the holder of the Invalides gets the raid"), FCoopParisRaids::GetExtraBank(ECoopParisCrown::Invalides, 1), 0);
	TestEqual(TEXT("the holder of the Arc gets the raid"), FCoopParisRaids::GetExtraBank(ECoopParisCrown::Arc, 0), 1);
	TestNotEqual(TEXT("for the Tower both take turns"), FCoopParisRaids::GetExtraBank(ECoopParisCrown::Tower, 0),
	             FCoopParisRaids::GetExtraBank(ECoopParisCrown::Tower, 1));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopParisEnemyPlacesTest, "RTS.Coop.Paris.Enemy.Places", CoopParisEnemyPlanTestsPrivate::Flags)
bool FCoopParisEnemyPlacesTest::RunTest(const FString&)
{
	using namespace CoopParisEnemyPlanTestsPrivate;
	const FCoopParisEnemyPlaces Places = MakePlaces();
	TestFalse(TEXT("a sleeping nest is no danger"), FCoopParisEnemyPlan::GetIsNearNest(Places.Nests[0], 0, Places));
	TestTrue(TEXT("a living one is"), FCoopParisEnemyPlan::GetIsNearNest(Places.Nests[0], Tower, Places));
	for (int32 Index = 0; Index < CoopParis::CrownCount; ++Index)
	{
		const ECoopParisCrown Crown = CoopParis::CrownAt(Index);
		const TArray<FVector> Quiet = FCoopParisEnemyPlan::ListAssemblies(Crown, 0, Places);
		const TArray<FVector> Shaking = FCoopParisEnemyPlan::ListAssemblies(Crown, CoopParis::AllCrowns, Places);
		TestTrue(TEXT("the first place lies towards the base"), Quiet.Num() > 0
		         && FVector::DistSquared2D(Quiet[0], Places.Base) < FVector::DistSquared2D(Places.Crowns[Index], Places.Base));
		TestTrue(TEXT("every crown keeps a place with all nests alive"), Shaking.Num() > 0);
		TestTrue(TEXT("nests take places away"), Shaking.Num() < Quiet.Num());
		TestFalse(TEXT("no place near a nest"), Shaking.ContainsByPredicate([&Places](const FVector& Place)
		{
			return FCoopParisEnemyPlan::GetIsNearNest(Place, CoopParis::AllCrowns, Places);
		}));
	}
	const TArray<FVector> Out = FCoopParisEnemyPlan::ListWaysOut(Places.Nests[1], Arc, Places);
	TestTrue(TEXT("out of a nest there is more than the base"), Out.Num() > 1);
	TestTrue(TEXT("the base is the last way out"), Out.Last().Equals(Places.Base));
	TestTrue(TEXT("a unit at its base still gets a place"),
	         FCoopParisEnemyPlan::ListWaysOut(Places.Base, 0, Places).Num() > 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopParisEnemyRetreatTest, "RTS.Coop.Paris.Enemy.Retreat", CoopParisEnemyPlanTestsPrivate::Flags)
bool FCoopParisEnemyRetreatTest::RunTest(const FString&)
{
	TestFalse(TEXT("a unit on its way stays"), FCoopParisRetreat::GetMustRemove(20000.0, 10.0));
	TestTrue(TEXT("one that arrived goes"), FCoopParisRetreat::GetMustRemove(500.0, 1.0));
	TestTrue(TEXT("one that got stuck goes too"), FCoopParisRetreat::GetMustRemove(20000.0, 600.0));
	return true;
}

namespace CoopParisEnemyPlanTestsPrivate
{
	template <typename RowType>
	void AddRows(const UClass& Spawner, const FName List, const EAllUnitType Type, TArray<FTrainingOption>& OutOptions)
	{
		const FArrayProperty* const Property = FindFProperty<FArrayProperty>(&Spawner, List);
		if (Property == nullptr)
		{
			return;
		}
		for (const RowType& Row : *Property->ContainerPtrToValuePtr<TArray<RowType>>(Spawner.GetDefaultObject()))
		{
			if (Row.UnitClass.IsNull() || not FPackageName::DoesPackageExist(Row.UnitClass.GetLongPackageName()))
			{
				continue;
			}
			if constexpr (std::is_same_v<RowType, FSquadTrainingOptionSetup>)
			{
				OutOptions.Add(FTrainingOption(Type, static_cast<uint8>(Row.SquadSubtype)));
			}
			else
			{
				OutOptions.Add(FTrainingOption(Type, static_cast<uint8>(Row.TankSubtype)));
			}
		}
	}

	/** Everything the plan may send, for groups larger than any difficulty makes them. */
	TArray<FTrainingOption> ListPlannedUnits()
	{
		constexpr int32 LargestGroup = 24;
		TArray<FTrainingOption> Planned;
		for (int32 Index = 0; Index < LargestGroup; ++Index)
		{
			Planned.AddUnique(FCoopParisEnemyPlan::GetAttackOption(Index));
			for (int32 Crown = 0; Crown < CoopParis::CrownCount; ++Crown)
			{
				Planned.AddUnique(FCoopParisEnemyPlan::GetGarrisonOption(CoopParis::CrownAt(Crown), Index));
			}
		}
		return Planned;
	}
}

// A unit without a row in the spawner is left out of the match with one line in the log.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopParisEnemyUnitsExistTest, "RTS.Coop.Paris.Enemy.UnitsExist", CoopParisEnemyPlanTestsPrivate::Flags)
bool FCoopParisEnemyUnitsExistTest::RunTest(const FString&)
{
	using namespace CoopParisEnemyPlanTestsPrivate;
	const UClass* const Spawner = LoadClass<ARTSAsyncSpawner>(
		nullptr, TEXT("/Game/RTS_Survival/Blueprints/Player/RTS_BP_RTSAsyncSpawner.RTS_BP_RTSAsyncSpawner_C"));
	if (not TestNotNull(TEXT("the spawner"), Spawner))
	{
		return false;
	}
	TArray<FTrainingOption> Known;
	AddRows<FSquadTrainingOptionSetup>(*Spawner, TEXT("SetupRusSquads"), EAllUnitType::UNType_Squad, Known);
	for (const FName List : {TEXT("SetupLightRusVehicles"), TEXT("SetupMediumRusVehicles"), TEXT("SetupHeavyRusVehicles")})
	{
		AddRows<FTankTrainingOptionSetup>(*Spawner, List, EAllUnitType::UNType_Tank, Known);
	}
	for (const FTrainingOption& Unit : ListPlannedUnits())
	{
		TestTrue(*(TEXT("the spawner can make ") + Unit.GetTrainingName()), Known.Contains(Unit));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopParisEnemyClassTest, "RTS.Coop.Paris.Enemy.Class", CoopParisEnemyPlanTestsPrivate::Flags)
bool FCoopParisEnemyClassTest::RunTest(const FString&)
{
	const ACoopParisEnemyController* const Default = GetDefault<ACoopParisEnemyController>();
	TInlineComponentArray<USkirmishSupplyCaptureComponent*> Captures(Default);
	TestEqual(TEXT("one capture component"), Captures.Num(), 1);
	TestTrue(TEXT("and it is the keeper of the crowns"), Captures.Num() == 1 && Captures[0]->IsA<UCoopParisCrownKeeper>());
	TArray<FString> Paths;
	ACoopParisEnemyController::AddClasses(Paths);
	TestTrue(TEXT("the headquarters is listed"), Paths.Num() > 0);
	for (const FString& Path : Paths)
	{
		TestTrue(*(TEXT("exists: ") + Path), FPackageName::DoesPackageExist(FSoftObjectPath(Path).GetLongPackageName()));
	}
	return true;
}
#endif
