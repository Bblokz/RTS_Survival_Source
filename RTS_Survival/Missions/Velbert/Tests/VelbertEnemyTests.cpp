// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Missions/Velbert/Enemy/VelbertEnemyRules.h"

#include "RTS_Survival/Missions/Velbert/VelbertEngine.h"

#include "Misc/AutomationTest.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Missions/Velbert/Data/VelbertData.h"
#include "RTS_Survival/Missions/Velbert/Enemy/VelbertColumnRules.h"
#include "RTS_Survival/Missions/Velbert/Rules/VelbertTypes.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace VelbertEnemyTestsPrivate
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	TArray<FEnemyPlacementUnit> MakeMixedAttack()
	{
		return {
			FEnemyPlacementUnit::MakeVehicle(ETankSubtype::Tank_T34_85), FEnemyPlacementUnit::MakeVehicle(ETankSubtype::Tank_T34_85),
			FEnemyPlacementUnit::MakeVehicle(ETankSubtype::Tank_SU_76), FEnemyPlacementUnit::MakeSquad(ESquadSubtype::Squad_Rus_Mosin),
			FEnemyPlacementUnit::MakeSquad(ESquadSubtype::Squad_Rus_Mosin), FEnemyPlacementUnit::MakeSquad(ESquadSubtype::Squad_Rus_Okhotnik)
		};
	}

	/** The road of the column in layout C, x north, y east, cm; it climbs lie 3 and comes back down the same ramp. */
	TArray<FVector> MakeColumnRoad()
	{
		return {
			FVector(29800.0, -13800.0, 0.0), FVector(25000.0, -12400.0, 0.0), FVector(22800.0, -6000.0, 0.0), FVector(22200.0, -4400.0, 0.0),
			FVector(21200.0, 2200.0, 0.0), FVector(20600.0, 10500.0, 0.0), FVector(22200.0, 19600.0, 0.0), FVector(23800.0, 25200.0, 0.0),
			FVector(25600.0, 30000.0, 0.0), FVector(25400.0, 32500.0, 0.0), FVector(18400.0, 32500.0, 0.0), FVector(16600.0, 33400.0, 0.0),
			FVector(18400.0, 32600.0, 0.0), FVector(25200.0, 32600.0, 0.0), FVector(24400.0, 37400.0, 0.0)
		};
	}

	const FVector LieThree(11000.0, 32000.0, 0.0);

	int32 CountKind(const TArray<FEnemyPlacementUnit>& Units, const FEnemyPlacementUnit& Kind)
	{
		return Units.FilterByPredicate([&Kind](const FEnemyPlacementUnit& Unit)
		{
			return Unit.Kind == Kind.Kind && Unit.VehicleSubtype == Kind.VehicleSubtype && Unit.SquadSubtype == Kind.SquadSubtype;
		}).Num();
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVelbertEnemyScaleTest, "RTS.Velbert.Enemy.Scale", VelbertEnemyTestsPrivate::Flags)

bool FVelbertEnemyScaleTest::RunTest(const FString& Parameters)
{
	using namespace VelbertEnemyTestsPrivate;
	const TArray<FEnemyPlacementUnit> Base = MakeMixedAttack();
	TestEqual(TEXT("Times 1 keeps the list"), VelbertEnemyRules::ScaleUnits(Base, 1.f).Num(), 6);
	TestEqual(TEXT("Times 1.5 rounds the whole list"), VelbertEnemyRules::ScaleUnits(Base, 1.5f).Num(), 9);
	const TArray<FEnemyPlacementUnit> Few = VelbertEnemyRules::ScaleUnits(Base, 0.1f);
	TestEqual(TEXT("Every kind keeps one unit"), Few.Num(), 4);
	for (const FEnemyPlacementUnit& Kind : Base)
	{
		TestEqual(TEXT("One of each kind"), CountKind(Few, Kind), 1);
	}
	TArray<FEnemyPlacementUnit> WithEmpty = Base;
	WithEmpty.AddDefaulted();
	TestEqual(TEXT("A row without a unit type is skipped"), VelbertEnemyRules::ScaleUnits(WithEmpty, 1.f).Num(), 6);
	TestTrue(TEXT("Nothing stays nothing"), VelbertEnemyRules::ScaleUnits({}, 2.f).IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVelbertEnemyPostTest, "RTS.Velbert.Enemy.Posts", VelbertEnemyTestsPrivate::Flags)

bool FVelbertEnemyPostTest::RunTest(const FString& Parameters)
{
	using enum EVelbertPostFit;
	const TArray<EVelbertPostFit> Posts = {Squad, Gun, Vehicle, Squad, Vehicle};
	const TArray<int32> Taken = VelbertEnemyRules::TakePosts(Posts, {Vehicle, Squad, Squad, Squad, Gun});
	TestTrue(TEXT("Every unit takes the first free post of its kind"), Taken == TArray<int32>({2, 0, 3, INDEX_NONE, 1}));
	TestTrue(TEXT("Without posts everybody goes to the ring"),
	         VelbertEnemyRules::TakePosts({}, {Gun, Squad}) == TArray<int32>({INDEX_NONE, INDEX_NONE}));
	TestTrue(TEXT("A tank"), VelbertEnemyRules::GetFit(FEnemyPlacementUnit::MakeVehicle(ETankSubtype::Tank_T34_85)) == Vehicle);
	TestTrue(TEXT("A gun with its crew"),
	         VelbertEnemyRules::GetFit(FEnemyPlacementUnit::MakeSquad(ESquadSubtype::Squad_Rus_Zis_76MM)) == Gun);
	TestTrue(TEXT("Riflemen"), VelbertEnemyRules::GetFit(FEnemyPlacementUnit::MakeSquad(ESquadSubtype::Squad_Rus_Mosin)) == Squad);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVelbertEnemyStuckTest, "RTS.Velbert.Enemy.Stuck", VelbertEnemyTestsPrivate::Flags)

bool FVelbertEnemyStuckTest::RunTest(const FString& Parameters)
{
	const FVelbertFighterNumbers Numbers;
	const float Long = Numbers.StuckSeconds + 1.f;
	constexpr double Way = 20000.0;
	FVelbertProgress Progress;
	const auto Watch = [&Progress, &Numbers](const double Remaining, const float Seconds, const bool bIsBusy)
	{
		return VelbertEnemyRules::WatchProgress(Progress, Remaining, Seconds, bIsBusy, Numbers);
	};
	TestTrue(TEXT("The first look only measures"), Watch(Way, Long, false) == EVelbertStuckAction::None);
	TestTrue(TEXT("A fight is no fault"), Watch(Way, Long, true) == EVelbertStuckAction::None);
	for (int32 Order = 0; Order < Numbers.StuckOrders; ++Order)
	{
		TestTrue(TEXT("Standing still orders again"), Watch(Way, Long, false) == EVelbertStuckAction::OrderAgain);
	}
	TestTrue(TEXT("Then it is removed"), Watch(Way, Long, false) == EVelbertStuckAction::Remove);
	TestTrue(TEXT("Progress is fine"), Watch(Way - Numbers.ProgressCm, Long, false) == EVelbertStuckAction::None);
	TestEqual(TEXT("Progress forgives the old orders"), Progress.OrdersWithout, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVelbertEnemyPathTest, "RTS.Velbert.Enemy.Path", VelbertEnemyTestsPrivate::Flags)

bool FVelbertEnemyPathTest::RunTest(const FString& Parameters)
{
	const TArray<FVector> Path = {FVector::ZeroVector, FVector(1000.0, 0.0, 0.0), FVector(1000.0, 2000.0, 500.0)};
	TestEqual(TEXT("The whole path, without heights"), VelbertEnemyRules::GetRemaining(Path[0], Path, 0), 3000.0);
	TestEqual(TEXT("Only the last leg"), VelbertEnemyRules::GetRemaining(Path[1], Path, 2), 2000.0);
	const TArray<FVector> Squad = {FVector(-10800.0, 10800.0, 900.0), FVector(-10700.0, 10700.0, 900.0), FVector(14100.0, 10100.0, 0.0),
		FVector(-10900.0, 10900.0, 900.0)};
	TestEqual(TEXT("One soldier left behind does not move his squad"), VelbertEnemyRules::FindMostCentral(Squad), 0);
	TestEqual(TEXT("No soldiers, no place"), VelbertEnemyRules::FindMostCentral({}), int32(INDEX_NONE));
	constexpr int32 Count = 8;
	constexpr double Radius = 1200.0;
	constexpr double LeastApart = 300.0;
	for (int32 First = 0; First < Count; ++First)
	{
		const FVector Place = VelbertEnemyRules::GetSpread(First, Count, Radius);
		TestTrue(TEXT("Inside the radius"), Place.Size2D() <= Radius);
		for (int32 Second = First + 1; Second < Count; ++Second)
		{
			const FVector Other = VelbertEnemyRules::GetSpread(Second, Count, Radius);
			TestTrue(TEXT("Two units do not share a place"), FVector::Dist2D(Place, Other) >= LeastApart);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVelbertEnemyAttackTest, "RTS.Velbert.Enemy.Attacks", VelbertEnemyTestsPrivate::Flags)

bool FVelbertEnemyAttackTest::RunTest(const FString& Parameters)
{
	TArray<FVelbertUnits> Main;
	Main.SetNum(FVelbertState::LieCount);
	TArray<FVelbertUnits> Small;
	Small.SetNum(1);
	TestTrue(TEXT("The first attack is the main one"), VelbertEnemyRules::FindAttack(Main, Small, 1, 1) == &Main[1]);
	TestTrue(TEXT("Later ones are small"), VelbertEnemyRules::FindAttack(Main, Small, 0, 3) == &Small[0]);
	TestTrue(TEXT("A missing row is no crash"), VelbertEnemyRules::FindAttack(Main, Small, 2, 2) == nullptr);
	TestTrue(TEXT("No lie, no attack"), VelbertEnemyRules::FindAttack(Main, Small, INDEX_NONE, 1) == nullptr);

	const TArray<FEnemyPlacementUnit> Units = VelbertEnemyTestsPrivate::MakeMixedAttack();
	TestEqual(TEXT("Half of six"), VelbertEnemyRules::TakePart(Units, 0, 2).Num(), 3);
	TestEqual(TEXT("The other half"), VelbertEnemyRules::TakePart(Units, 1, 2).Num(), 3);
	TestTrue(TEXT("One unit has no second half"), VelbertEnemyRules::TakePart({Units[0]}, 1, 2).IsEmpty());

	FVelbertState State;
	State.Stage = EVelbertStageId::Lie2;
	TestTrue(TEXT("On to the next lie"), VelbertEnemyRules::GetNextGoal(State) == EVelbertPlace::Lie2);
	State.Stage = EVelbertStageId::GoHome;
	TestTrue(TEXT("Home after the last lie"), VelbertEnemyRules::GetNextGoal(State) == EVelbertPlace::None);
	State.Stage = EVelbertStageId::HoldWorkshop;
	State.bIsLieBroken = true;
	TestTrue(TEXT("To the workshop when it broke"), VelbertEnemyRules::GetNextGoal(State) == EVelbertPlace::Workshop);
	State.Stage = EVelbertStageId::Ended;
	TestTrue(TEXT("Home at the end"), VelbertEnemyRules::GetNextGoal(State) == EVelbertPlace::None);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVelbertEnemyDivisionTest, "RTS.Velbert.Enemy.Division", VelbertEnemyTestsPrivate::Flags)

bool FVelbertEnemyDivisionTest::RunTest(const FString& Parameters)
{
	constexpr float Hold = 360.f;
	constexpr float Again = 110.f;
	TestEqual(TEXT("None at the start"), VelbertEnemyRules::CountReservesDue(Hold, Hold, Again), 0);
	TestEqual(TEXT("One after the pause"), VelbertEnemyRules::CountReservesDue(Hold, Hold - Again, Again), 1);
	TestEqual(TEXT("Three in the whole time"), VelbertEnemyRules::CountReservesDue(Hold, 1.f, Again), 3);
	TestEqual(TEXT("None when it is over"), VelbertEnemyRules::CountReservesDue(Hold, 0.f, Again), 0);
	TestEqual(TEXT("No pause means no reserve"), VelbertEnemyRules::CountReservesDue(Hold, 1.f, 0.f), 0);

	const TArray<FVector> Path = {FVector::ZeroVector, FVector(1000.0, 0.0, 0.0), FVector(1000.0, 3000.0, 0.0)};
	constexpr double LeastLeft = 500.0;
	TestEqual(TEXT("Nothing driven"), VelbertEnemyRules::CutPath(Path, 0.0, LeastLeft).Num(), 3);
	const TArray<FVector> Half = VelbertEnemyRules::CutPath(Path, 2000.0, LeastLeft);
	TestEqual(TEXT("The first leg is behind it"), Half.Num(), 2);
	TestTrue(TEXT("It stands on the second leg"), Half[0].Equals(FVector(1000.0, 1000.0, 0.0), 0.1));
	const TArray<FVector> Far = VelbertEnemyRules::CutPath(Path, 1000000.0, LeastLeft);
	TestEqual(TEXT("Never nearer than the least"), VelbertEnemyRules::GetRemaining(Far[0], Far, 1), LeastLeft, 0.1);
	TestEqual(TEXT("A short path stays whole"), VelbertEnemyRules::CutPath(Path, 1000.0, 5000.0).Num(), 3);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVelbertColumnPlanTest, "RTS.Velbert.Column.Plan", VelbertEnemyTestsPrivate::Flags)

bool FVelbertColumnPlanTest::RunTest(const FString& Parameters)
{
	using namespace VelbertEnemyTestsPrivate;
	const TArray<FVector> Road = MakeColumnRoad();
	const FVelbertColumnPlan Plan = VelbertColumnRules::MakePlan(Road, LieThree);
	TestEqual(TEXT("It looks from the top"), Plan.Look, 11);
	TestEqual(TEXT("The others wait before the junction"), Plan.Wait, 8);
	TestEqual(TEXT("The first one is back at the junction"), Plan.Rejoin, 13);
	TestEqual(TEXT("The short way leaves the climb out"), Plan.Short.Num(), 11);
	TestTrue(TEXT("Both end at the same place"), Plan.Short.Last() == Plan.Long.Last());
	TestTrue(TEXT("From the junction to the exit"), Plan.Short[Plan.Wait + 1] == Road[Plan.Rejoin]);

	const auto Flee = [&Plan](const bool bIsLong, const int32 Next)
	{
		return VelbertColumnRules::GetFleeWay(Plan, FVelbertColumnWay{bIsLong, Next});
	};
	TestFalse(TEXT("Before the junction nobody climbs any more"), Flee(true, 5).bIsLong);
	TestEqual(TEXT("It drives on to the same point"), Flee(true, 5).Next, 5);
	TestTrue(TEXT("On the ramp it turns round"), Flee(true, 10).bIsLong && Flee(true, 10).Next == Plan.Rejoin);
	TestEqual(TEXT("On its way back it goes on"), Flee(true, 12).Next, 12);
	TestEqual(TEXT("The others go on"), Flee(false, 9).Next, 9);
	TestTrue(TEXT("Up at the lie"), VelbertColumnRules::GetIsUp(Plan, FVelbertColumnWay{true, 11}));
	TestFalse(TEXT("On the road again"), VelbertColumnRules::GetIsUp(Plan, FVelbertColumnWay{true, 14}));

	FVelbertColumnPlan Back = Plan;
	const FVector Guns(27900.0, 26600.0, 0.0);
	const double FromGuns = FVelbertWorldNumbers().ColumnWaitFromGunsCm;
	VelbertColumnRules::MoveWaitBack(Back, Guns, FromGuns);
	TestTrue(TEXT("The others wait away from the howitzers"), FVector::Dist2D(Back.Short[Back.Wait], Guns) >= FromGuns);
	TestTrue(TEXT("But not farther back than needed"), FVector::Dist2D(Back.Short[Back.Wait], Guns) < FromGuns + 300.0);
	TestTrue(TEXT("The wait lies on the road"), VelbertColumnRules::GetDistanceToRoad(Back.Long[Back.Wait], Road) < 1.0);
	TestTrue(TEXT("It still looks from the top and comes back to the same point"), Back.Long[Back.Look] == Road[Plan.Look] && Back.Long[Back.Rejoin] == Road[Plan.Rejoin]);
	TestTrue(TEXT("The short way still leaves only the climb out"), Back.Short[Back.Junction] == Road[Plan.Wait] && Back.Short[Back.Junction + 1] == Road[Plan.Rejoin]);
	const FVelbertColumnWay Between = VelbertColumnRules::GetFleeWay(Back, FVelbertColumnWay{true, Back.Junction});
	TestTrue(TEXT("Between wait and junction it flees along the road"), not Between.bIsLong && Between.Next == Back.Junction);

	TestTrue(TEXT("A strike across the road is meant for the column"), VelbertColumnRules::GetIsStrikeOnRoad(FVector(10000.0, 0.0, 0.0), FVector(30000.0, 0.0, 0.0), Road, 2500.0));
	// Its two ends are 25.02 m from the end of the road, its middle 24.9 m.
	const TArray<FVector> West = {FVector(-10000.0, 0.0, 0.0), FVector(0.0, 0.0, 900.0)};
	TestTrue(TEXT("A short line that is near only in its middle counts, whatever its height"),
	         VelbertColumnRules::GetIsStrikeOnRoad(FVector(2490.0, -250.0, 0.0), FVector(2490.0, 250.0, 0.0), West, 2500.0));
	TestTrue(TEXT("A strike on one place is measured from there"), VelbertColumnRules::GetIsStrikeOnRoad(FVector(2400.0, 0.0, 0.0), FVector(2400.0, 0.0, 0.0), West, 2500.0));
	TestFalse(TEXT("One on the howitzers is not"), VelbertColumnRules::GetIsStrikeOnRoad(Guns, Guns, Road, FVelbertWorldNumbers().ColumnStrikeCm));

	const FVelbertColumnPlan Straight = VelbertColumnRules::MakePlan({Road[0], Road[1]}, Road[1]);
	TestFalse(TEXT("A road that ends at the lie has no climb"), Straight.GetHasClimb());
	TestEqual(TEXT("Everybody drives it"), Straight.Short.Num(), 2);
	TestTrue(TEXT("No road is no crash"), VelbertColumnRules::MakePlan({}, LieThree).Long.IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVelbertColumnAimTest, "RTS.Velbert.Column.Aim", VelbertEnemyTestsPrivate::Flags)

bool FVelbertColumnAimTest::RunTest(const FString& Parameters)
{
	const TArray<FVector> Vehicles = {FVector(20000.0, 0.0, 500.0), FVector(21800.0, 0.0, 500.0)};
	const auto GetIsAimed = [&Vehicles](const FVector& Place, const double SplashCm)
	{
		return VelbertColumnRules::GetIsAimedAtColumn(Place, Vehicles, SplashCm);
	};
	constexpr double NoBlast = 0.0;
	constexpr double BigBlast = 1400.0;
	TestTrue(TEXT("Beside a vehicle"), GetIsAimed(FVector(21800.0, 1400.0, 0.0), NoBlast));
	TestFalse(TEXT("16 m away it was meant for somebody else"), GetIsAimed(FVector(21800.0, 1600.0, 0.0), NoBlast));
	TestTrue(TEXT("A big blast reaches farther"), GetIsAimed(FVector(21800.0, 1600.0, 0.0), BigBlast));
	TestFalse(TEXT("Fire on another hill never counts"), GetIsAimed(FVector(-20000.0, 0.0, 0.0), BigBlast));
	TestFalse(TEXT("No column, no attack"), VelbertColumnRules::GetIsAimedAtColumn(Vehicles[0], {}, BigBlast));

	// The mission reads the places of the orders by the name of the list; when somebody renames it, this says so.
	const FStructProperty* const Queue = FindFProperty<FStructProperty>(UCommandData::StaticClass(), TEXT("M_TCommands"));
	TestTrue(TEXT("The order queue is still readable"), Queue && Queue->Struct == FQueueCommand::StaticStruct() && Queue->ArrayDim > 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVelbertColumnSightTest, "RTS.Velbert.Column.Sight", VelbertEnemyTestsPrivate::Flags)

bool FVelbertColumnSightTest::RunTest(const FString& Parameters)
{
	const TArray<FVector> Road = {FVector::ZeroVector, FVector(20000.0, 0.0, 0.0)};
	const FVelbertWorldNumbers Numbers;
	const auto GetIsInSight = [&Road, &Numbers](const FVector& Unit, const FVector& Vehicle)
	{
		return VelbertColumnRules::GetIsInSight(Unit, Road, Vehicle, Numbers.ColumnSightCm, Numbers.ColumnLookCm);
	};
	const FVector Vehicle(5000.0, 0.0, 300.0);
	TestTrue(TEXT("Beside the road"), GetIsInSight(FVector(6000.0, 4000.0, 0.0), Vehicle));
	TestFalse(TEXT("Behind the strip"), GetIsInSight(FVector(6000.0, 4600.0, 0.0), Vehicle));
	TestFalse(TEXT("In the strip, but no vehicle is near"), GetIsInSight(FVector(15000.0, 0.0, 0.0), Vehicle));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVelbertColumnStripTest, "RTS.Velbert.Column.Strip", VelbertEnemyTestsPrivate::Flags)

bool FVelbertColumnStripTest::RunTest(const FString& Parameters)
{
	const FName Arrival = TEXT("ColumnArrives");
	FVelbertState State;
	State.Stage = EVelbertStageId::Lie3;
	TestFalse(TEXT("No strip before the announcement"), VelbertColumnRules::GetIsStripShown(State, NAME_None, 0.f));
	State.Stage = EVelbertStageId::GoHome;
	State.Column.WarnLeft = 60.f;
	TestTrue(TEXT("It is there from the announcement on"), VelbertColumnRules::GetIsStripShown(State, NAME_None, 0.f));
	TestFalse(TEXT("Not in the film of the lie"), VelbertColumnRules::GetIsStripShown(State, TEXT("LieFalls3"), 3.f));
	State.Column.WarnLeft = 0.f;
	State.Column.bIsOnMap = true;
	TestFalse(TEXT("The film of the arrival begins without it"), VelbertColumnRules::GetIsStripShown(State, Arrival, 1.f));
	TestTrue(TEXT("And lights it up"), VelbertColumnRules::GetIsStripShown(State, Arrival, 5.f));
	State.bIsLieBroken = true;
	TestFalse(TEXT("A broken lie needs none"), VelbertColumnRules::GetIsStripShown(State, NAME_None, 0.f));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVelbertHiddenStartTest, "RTS.Velbert.Enemy.HiddenStart", VelbertEnemyTestsPrivate::Flags)

bool FVelbertHiddenStartTest::RunTest(const FString& Parameters)
{
	constexpr double Hidden = 9000.0;
	const FVector First = FVector::ZeroVector;
	const FVector Second(20000.0, 0.0, 0.0);
	const TArray<FVector> Starts = {First, Second};
	const TArray<FVector> Nobody;
	const auto Find = [&](const TArray<FVector>& Units, const TArray<FVector>& Cameras)
	{
		return VelbertEnemyRules::FindHiddenStart(Starts, Units, Cameras, Hidden);
	};
	const FVector AtFirst(0.0, 5000.0, 0.0);
	const FVector AtSecond(18000.0, 0.0, 0.0);
	TestEqual(TEXT("Nobody there"), Find(Nobody, Nobody), 0);
	TestEqual(TEXT("Everybody far away"), Find({FVector(0.0, 9500.0, 0.0)}, Nobody), 0);
	TestEqual(TEXT("A unit at the first start"), Find({AtFirst}, Nobody), 1);
	TestEqual(TEXT("Only the camera at the first start"), Find(Nobody, {AtFirst}), 1);
	TestEqual(TEXT("A unit at the first, the camera at the second: the fog hides it there"), Find({AtFirst}, {AtSecond}), 1);
	TestEqual(TEXT("The camera sees both"), Find(Nobody, {AtFirst, AtSecond}), 0);
	TestEqual(TEXT("Units at both: it waits"), Find({AtFirst, AtSecond}, Nobody), static_cast<int32>(INDEX_NONE));
	TestEqual(TEXT("Then the farther one"), VelbertEnemyRules::FindFarthestStart(Starts, {FVector(4000.0, 0.0, 0.0), AtSecond}), 0);
	TestEqual(TEXT("The other way round"), VelbertEnemyRules::FindFarthestStart(Starts, {FVector(1000.0, 0.0, 0.0), AtSecond}), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVelbertColumnFileTest, "RTS.Velbert.Column.File", VelbertEnemyTestsPrivate::Flags)

bool FVelbertColumnFileTest::RunTest(const FString& Parameters)
{
	constexpr double Gap = 1800.0;
	TestFalse(TEXT("It rolls on a little nearer than the gap"), VelbertColumnRules::GetMustStand(false, 1500.0, Gap));
	TestTrue(TEXT("It stops when it is too near"), VelbertColumnRules::GetMustStand(false, 1000.0, Gap));
	TestTrue(TEXT("It waits until the gap is there again"), VelbertColumnRules::GetMustStand(true, 1500.0, Gap));
	TestFalse(TEXT("Then it drives"), VelbertColumnRules::GetMustStand(true, Gap, Gap));

	const TArray<FVector> Way = {FVector::ZeroVector, FVector(1000.0, 0.0, 0.0), FVector(3000.0, 0.0, 0.0)};
	int32 Next = 0;
	TestTrue(TEXT("Before the exit"), VelbertColumnRules::GetPlaceBeforeEnd(Way, 500.0, Next).Equals(FVector(2500.0, 0.0, 0.0), 0.1));
	TestEqual(TEXT("It drives to the last point"), Next, 2);
	TestTrue(TEXT("On the leg before"), VelbertColumnRules::GetPlaceBeforeEnd(Way, 2500.0, Next).Equals(FVector(500.0, 0.0, 0.0), 0.1));
	TestEqual(TEXT("And to the point after it"), Next, 1);
	TestTrue(TEXT("Never before the start"), VelbertColumnRules::GetPlaceBeforeEnd(Way, 9000.0, Next).Equals(FVector::ZeroVector));
	return true;
}

#endif
