// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Missions/Warsaw/Enemy/WarsawEnemyRules.h"

#include "RTS_Survival/Missions/Warsaw/WarsawEngine.h"

#include "Misc/AutomationTest.h"
#include "RTS_Survival/Missions/Warsaw/Data/WarsawData.h"
#include "RTS_Survival/Missions/Warsaw/Poles/WarsawPolesPart.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace WarsawEnemyTestsPrivate
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	TArray<FEnemyPlacementUnit> MakeMixedRaid()
	{
		return {
			FEnemyPlacementUnit::MakeVehicle(ETankSubtype::Tank_T34_85), FEnemyPlacementUnit::MakeVehicle(ETankSubtype::Tank_T34_85),
			FEnemyPlacementUnit::MakeVehicle(ETankSubtype::Tank_SU_76), FEnemyPlacementUnit::MakeSquad(ESquadSubtype::Squad_Rus_Mosin),
			FEnemyPlacementUnit::MakeSquad(ESquadSubtype::Squad_Rus_Mosin), FEnemyPlacementUnit::MakeSquad(ESquadSubtype::Squad_Rus_Okhotnik)
		};
	}

	int32 CountKind(const TArray<FEnemyPlacementUnit>& Units, const FEnemyPlacementUnit& Kind)
	{
		return Units.FilterByPredicate([&Kind](const FEnemyPlacementUnit& Unit)
		{
			return Unit.Kind == Kind.Kind && Unit.VehicleSubtype == Kind.VehicleSubtype && Unit.SquadSubtype == Kind.SquadSubtype;
		}).Num();
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWarsawEnemyScaleTest, "RTS.Warsaw.Enemy.Scale", WarsawEnemyTestsPrivate::Flags)

bool FWarsawEnemyScaleTest::RunTest(const FString& Parameters)
{
	using namespace WarsawEnemyTestsPrivate;
	const TArray<FEnemyPlacementUnit> Base = MakeMixedRaid();
	TestEqual(TEXT("Times 1 keeps the list"), WarsawEnemyRules::ScaleUnits(Base, 1.f).Num(), 6);
	TestEqual(TEXT("Times 1.5 rounds the whole list"), WarsawEnemyRules::ScaleUnits(Base, 1.5f).Num(), 9);
	const TArray<FEnemyPlacementUnit> Few = WarsawEnemyRules::ScaleUnits(Base, 0.1f);
	TestEqual(TEXT("Every kind keeps one unit"), Few.Num(), 4);
	for (const FEnemyPlacementUnit& Kind : Base)
	{
		TestEqual(TEXT("One of each kind"), CountKind(Few, Kind), 1);
	}
	TArray<FEnemyPlacementUnit> WithEmpty = Base;
	WithEmpty.AddDefaulted();
	TestEqual(TEXT("A row without a unit type is skipped"), WarsawEnemyRules::ScaleUnits(WithEmpty, 1.f).Num(), 6);
	TestTrue(TEXT("Nothing stays nothing"), WarsawEnemyRules::ScaleUnits({}, 2.f).IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWarsawEnemyPostTest, "RTS.Warsaw.Enemy.Posts", WarsawEnemyTestsPrivate::Flags)

bool FWarsawEnemyPostTest::RunTest(const FString& Parameters)
{
	using enum EWarsawPostFit;
	const TArray<EWarsawPostFit> Posts = {Squad, Gun, Vehicle, Squad, Vehicle};
	const TArray<int32> Taken = WarsawEnemyRules::TakePosts(Posts, {Vehicle, Squad, Squad, Squad, Gun});
	TestTrue(TEXT("Every unit takes the first free post of its kind"), Taken == TArray<int32>({2, 0, 3, INDEX_NONE, 1}));
	TestTrue(TEXT("Without posts everybody goes to the ring"),
	         WarsawEnemyRules::TakePosts({}, {Gun, Squad}) == TArray<int32>({INDEX_NONE, INDEX_NONE}));
	TestTrue(TEXT("A tank"), WarsawEnemyRules::GetFit(FEnemyPlacementUnit::MakeVehicle(ETankSubtype::Tank_T34_85)) == Vehicle);
	TestTrue(TEXT("A gun with its crew"),
	         WarsawEnemyRules::GetFit(FEnemyPlacementUnit::MakeSquad(ESquadSubtype::Squad_Rus_Zis_76MM)) == Gun);
	TestTrue(TEXT("Riflemen"), WarsawEnemyRules::GetFit(FEnemyPlacementUnit::MakeSquad(ESquadSubtype::Squad_Rus_Mosin)) == Squad);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWarsawEnemyStuckTest, "RTS.Warsaw.Enemy.Stuck", WarsawEnemyTestsPrivate::Flags)

bool FWarsawEnemyStuckTest::RunTest(const FString& Parameters)
{
	const FWarsawFighterNumbers Numbers;
	const float Long = Numbers.StuckSeconds + 1.f;
	constexpr double Way = 20000.0;
	FWarsawProgress Progress;
	const auto Watch = [&Progress, &Numbers](const double Remaining, const float Seconds, const bool bIsBusy)
	{
		return WarsawEnemyRules::WatchProgress(Progress, Remaining, Seconds, bIsBusy, Numbers);
	};
	TestTrue(TEXT("The first look only measures"), Watch(Way, Long, false) == EWarsawStuckAction::None);
	TestTrue(TEXT("A fight is no fault"), Watch(Way, Long, true) == EWarsawStuckAction::None);
	for (int32 Order = 0; Order < Numbers.StuckOrders; ++Order)
	{
		TestTrue(TEXT("Standing still orders again"), Watch(Way, Long, false) == EWarsawStuckAction::OrderAgain);
	}
	TestTrue(TEXT("Then it is removed"), Watch(Way, Long, false) == EWarsawStuckAction::Remove);
	TestTrue(TEXT("Progress is fine"), Watch(Way - Numbers.ProgressCm, Long, false) == EWarsawStuckAction::None);
	TestEqual(TEXT("Progress forgives the old orders"), Progress.OrdersWithout, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWarsawEnemyPathTest, "RTS.Warsaw.Enemy.Path", WarsawEnemyTestsPrivate::Flags)

bool FWarsawEnemyPathTest::RunTest(const FString& Parameters)
{
	const TArray<FVector> Path = {FVector::ZeroVector, FVector(1000.0, 0.0, 0.0), FVector(1000.0, 2000.0, 500.0)};
	TestEqual(TEXT("The whole path, without heights"), WarsawEnemyRules::GetRemaining(Path[0], Path, 0), 3000.0);
	TestEqual(TEXT("Only the last leg"), WarsawEnemyRules::GetRemaining(Path[1], Path, 2), 2000.0);
	constexpr int32 Count = 8;
	constexpr double Radius = 1200.0;
	constexpr double LeastApart = 300.0;
	for (int32 First = 0; First < Count; ++First)
	{
		const FVector Place = WarsawEnemyRules::GetSpread(First, Count, Radius);
		TestTrue(TEXT("Inside the radius"), Place.Size2D() <= Radius);
		for (int32 Second = First + 1; Second < Count; ++Second)
		{
			const FVector Other = WarsawEnemyRules::GetSpread(Second, Count, Radius);
			TestTrue(TEXT("Two units do not share a place"), FVector::Dist2D(Place, Other) >= LeastApart);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWarsawEnemyBatteryTest, "RTS.Warsaw.Enemy.Battery", WarsawEnemyTestsPrivate::Flags)

bool FWarsawEnemyBatteryTest::RunTest(const FString& Parameters)
{
	const FVector Battery(24500.0, -14600.0, 0.0);
	const FVector OldTown(7300.0, -12600.0, 0.0);
	constexpr double Range = 25000.0;
	constexpr double YardRadius = 3500.0;
	const auto GetMayFire = [&](const FVector& Target, const TArray<FVector>& Yards)
	{
		return WarsawEnemyRules::GetMayBatteryFireAt(Target, Battery, Range, Yards, YardRadius);
	};
	TestTrue(TEXT("Open ground in reach"), GetMayFire(FVector(15000.0, -14600.0, 0.0), {OldTown}));
	TestFalse(TEXT("Out of reach"), GetMayFire(FVector(-13500.0, -27500.0, 0.0), {}));
	TestFalse(TEXT("Next to a living yard"), GetMayFire(OldTown + FVector(3000.0, 0.0, 0.0), {OldTown}));
	TestTrue(TEXT("The same place once the pocket fell"), GetMayFire(OldTown + FVector(3000.0, 0.0, 0.0), {}));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWarsawEnemyBatteryWarningTest, "RTS.Warsaw.Enemy.BatteryWarning", WarsawEnemyTestsPrivate::Flags)

bool FWarsawEnemyBatteryWarningTest::RunTest(const FString& Parameters)
{
	FWarsawBatteryWarning Warned;
	TestFalse(TEXT("Nobody was told"), Warned.Step(100.0, true, {}, false));
	TestFalse(TEXT("The line runs"), Warned.Step(103.0, true, 102.0, true));
	TestFalse(TEXT("Just told"), Warned.Step(108.0, true, 102.0, false));
	TestFalse(TEXT("Four seconds later"), Warned.Step(112.0, true, 102.0, false));
	TestTrue(TEXT("Five seconds later"), Warned.Step(113.0, true, 102.0, false));
	TestTrue(TEXT("For the whole match"), Warned.Step(114.0, false, {}, true));
	FWarsawBatteryWarning Early;
	TestFalse(TEXT("Told long before the first target"), Early.Step(50.0, false, 49.0, false));
	TestTrue(TEXT("No more waiting then"), Early.Step(200.0, true, 49.0, false));
	FWarsawBatteryWarning Mute;
	TestFalse(TEXT("No voice"), Mute.Step(10.0, true, {}, false));
	TestTrue(TEXT("It does not wait for ever"), Mute.Step(50.0, true, {}, false));
	const FVector Landing = WarsawEnemyRules::GetLanding(FVector(0.0, 0.0, 500.0), FVector(100.0, 0.0, 1000.0), -1000.0, 500.0);
	TestTrue(TEXT("Up and down again takes two seconds"), Landing.Equals(FVector(200.0, 0.0, 500.0), 0.1));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWarsawEnemyBatteryShellsTest, "RTS.Warsaw.Enemy.BatteryShells", WarsawEnemyTestsPrivate::Flags)

bool FWarsawEnemyBatteryShellsTest::RunTest(const FString& Parameters)
{
	FWarsawState State;
	State.Stage = EWarsawStageId::Citadel;
	TestTrue(TEXT("It fires while the fight goes on"), WarsawEnemyRules::GetHasBatteryShells(State));
	State.Stage = EWarsawStageId::Ended;
	TestFalse(TEXT("Silent in the end film, although the dump stands"), WarsawEnemyRules::GetHasBatteryShells(State));
	State.Stage = EWarsawStageId::Citadel;
	State.Sites.Add(EWarsawSite::AmmoDump);
	TestFalse(TEXT("Silent without the dump"), WarsawEnemyRules::GetHasBatteryShells(State));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWarsawPolesPostTest, "RTS.Warsaw.Poles.Posts", WarsawEnemyTestsPrivate::Flags)

bool FWarsawPolesPostTest::RunTest(const FString& Parameters)
{
	constexpr bool bIsSquad = false;
	constexpr bool bIsGun = true;
	FWarsawPocketState Pocket;
	TestTrue(TEXT("A hungry pocket has defenders"), UWarsawPolesPart::GetIsPostWanted(Pocket, bIsSquad));
	TestFalse(TEXT("Guns come with joining"), UWarsawPolesPart::GetIsPostWanted(Pocket, bIsGun));
	Pocket.Life = EWarsawPocketLife::Joined;
	TestTrue(TEXT("A joined pocket has guns"), UWarsawPolesPart::GetIsPostWanted(Pocket, bIsGun));
	TestTrue(TEXT("Replaced after the wait"), UWarsawPolesPart::GetMayReplace(Pocket, 0.f));
	TestFalse(TEXT("Not before"), UWarsawPolesPart::GetMayReplace(Pocket, 1.f));
	Pocket.Food = 0.f;
	TestFalse(TEXT("Nobody comes without food"), UWarsawPolesPart::GetMayReplace(Pocket, 0.f));
	Pocket.Life = EWarsawPocketLife::Fallen;
	TestFalse(TEXT("A fallen pocket has nobody"), UWarsawPolesPart::GetIsPostWanted(Pocket, bIsSquad));
	return true;
}

#endif
