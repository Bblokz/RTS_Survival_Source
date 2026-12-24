#include "Misc/AutomationTest.h"
#include "RTS_Survival/Enemy/Skirmish/Walls/SkirmishWallComponent.h"
#include "../Scripts/CoopRecipeValidation.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/AircraftBombing/GA_AircraftBombing.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/AircraftStrafing/GA_AircraftStrafing.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/FireStrikes/GA_IncendiaryAirStrike.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/ReconFlight/GA_ReconFlight.h"

#include "RTS_Survival/Enemy/EnemyWaves/AttackRoute/CoopRouteWork.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopMusterTest, "RTS.Coop.Enemy.MusterClearance",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCoopMusterTest::RunTest(const FString&)
{
	auto* Walls = NewObject<USkirmishWallComponent>();
	const FVector Slot(15943., -18337., 149.);
	const FVector Second(15943., -21757., 149.);
	const FVector2D Half(180., 180.);
	const auto Blocked = [Walls, Half](const FVector& Point)
	{
		return Walls->GetIsNearWallLine(FTransform(Point), Half, 0.);
	};
	TestFalse(TEXT("no implicit reservation"), Blocked(Slot));
	Walls->ReserveCoopMuster(FBox2D(FVector2D(Slot) - Half, FVector2D(Slot) + Half));
	TestTrue(TEXT("first departure"), Blocked(Slot));
	TestFalse(TEXT("outside departure"), Blocked(Second));
	Walls->ReserveCoopMuster(FBox2D(FVector2D(Second) - Half, FVector2D(Second) + Half));
	TestTrue(TEXT("new departure"), Blocked(Second));
	TestTrue(TEXT("recurring departure still clear"), Blocked(Slot));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopLimitTest,"RTS.Coop.Enemy.Limits",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCoopLimitTest::RunTest(const FString& Parameters)
{
	constexpr int32 Army[][4] =
	{
		{72,60,96,84},{96,84,120,108},{120,108,144,132},{144,132,168,156},{156,144,180,168}
	};
	constexpr int32 Pressure[][4] =
	{
		{144,168,120,132},{192,216,168,180},{252,276,228,240},{408,432,384,396},{432,456,408,420}
	};
	constexpr int32 Growth[] = {36,24,24,60};
	constexpr int32 Positions[] = {2,3,4,5,5};
	constexpr int32 Styles = 4;
	constexpr int32 Pairs = 20;
	constexpr int64 HomeStep = 120000;
	constexpr int64 AttackStep = 240000;
	for (int32 Index = 0; Index < Pairs; ++Index)
	{
		const int32 Level = Index / Styles;
		const int32 Style = Index % Styles;
		const FCoopEnemyLimits Limits{static_cast<ERTSGameDifficulty>(Level), static_cast<ESkirmishPersonality>(Style)};
		TestEqual(TEXT("positions"),Limits.Positions(),Positions[Level] + (Style == 2));
		for (int32 Step = 0; Step <= 5; ++Step)
		{
			const int32 Expected = Army[Level][Style] * (4 + FMath::Min(Step,4)) / 8;
			const int32 Attack = Pressure[Level][Style] + FMath::Min(Step,3) * Growth[Style];
			TestEqual(TEXT("army start"),Limits.Army(Step * HomeStep),Expected);
			TestEqual(TEXT("army last"),Limits.Army((Step+1) * HomeStep-1),Expected);
			TestEqual(TEXT("attack start"),Limits.Pressure(Step * AttackStep),Attack);
			TestEqual(TEXT("attack last"),Limits.Pressure((Step+1) * AttackStep-1),Attack);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopCommitmentTest,"RTS.Coop.Enemy.Commitments",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCoopCommitmentTest::RunTest(const FString& Parameters)
{
	FCoopPressureLedger Ledger;
	Ledger.Limit = FCoopEnemyLimits().Pressure(0);
	const TArray<FCoopCharge> Aircraft = {{1,20,1},{2,20,2},{3,20,2}};
	TestEqual(TEXT("both sectors"),Ledger.Reserve(Aircraft,{}).Num(),3);
	TestEqual(TEXT("flight"),Ledger.Used.Total(),60);
	const TArray<FCoopCharge> Ground =
	{
		{4,4,1},{5,4,1},{6,4,1},{7,20,1},{8,20,1},{9,12,1},{10,12,1},
		{11,4,2},{12,4,2},{13,4,2},{14,4,2},{15,4,2},{16,20,2},{17,20,2},{18,12,2}
	};
	const auto Sent = Ledger.Reserve(Ground,{});
	TestEqual(TEXT("first"),Ledger.Used.First,88);
	TestEqual(TEXT("second"),Ledger.Used.Second,104);
	TestFalse(TEXT("full"),Ledger.Admit({19,1,1}));
	TArray<FCoopCharge> Tail;
	for (const auto& Row : Ground)
	{
		if (not Sent.Contains(Row.Ticket))
		{
			Tail.Add(Row);
		}
	}
	TestEqual(TEXT("one pending pair of squads each"),Tail.Num(),4);
	TestTrue(TEXT("exit"),Ledger.Release(1));
	TestFalse(TEXT("duplicate exit"),Ledger.Release(1));
	TestEqual(TEXT("followup"),Ledger.Reserve(Tail,{}).Num(),4);
	Ledger.Retarget(2);
	TestEqual(TEXT("retarget all"),Ledger.Used.First,0);
	TestEqual(TEXT("pressure retained"),Ledger.Used.Second,188);
	TestTrue(TEXT("sole HQ"),Ledger.Admit({19,4,1}));
	Ledger.Absorb({20,20,2});
	Ledger.Absorb({20,20,2});
	TestEqual(TEXT("overrun once"),Ledger.Used.Total(),212);
	TestFalse(TEXT("block additions"),Ledger.Admit({21,1,2}));
	Ledger.Retarget(0);
	Ledger.Limit = 300;
	TestFalse(TEXT("all lost"),Ledger.Admit({21,1,2}));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopPairTest,"RTS.Coop.Enemy.Pairing",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCoopPairTest::RunTest(const FString& Parameters)
{
	FCoopPressureLedger Ledger;
	Ledger.Limit = 100;
	TestFalse(TEXT("sector cap"),Ledger.Admit({1,61,1}));
	TestTrue(TEXT("exact sector"),Ledger.Admit({1,60,1}));
	TestTrue(TEXT("rollback"),Ledger.Release(1));
	const TArray<FCoopCharge> Units = {{2,10,1},{3,10,2},{4,10,2}};
	TestTrue(TEXT("cannot strand tail"),Ledger.Reserve(Units,{2,1}).IsEmpty());
	TestEqual(TEXT("atomic"),Ledger.Used.Total(),0);
	FCoopDispatch Recipe;
	Recipe.Capacity = {2,1};
	for (const auto& Row : Units)
	{
		auto& Unit = Recipe.Units.AddDefaulted_GetRef();
		Unit.Sector = Row.Owner;
		Unit.CV = Row.CV;
	}
	TestEqual(TEXT("validation"),CoopEnemy::Validate(ECoopSource::Sortie,Recipe,100),FName(TEXT("ImpossiblePair")));
	Recipe.Capacity = {3,2};
	TestTrue(TEXT("legal"),CoopEnemy::Validate(ECoopSource::Sortie,Recipe,100).IsNone());
	Ledger.Retarget(1);
	TestEqual(TEXT("sole march"),Ledger.Reserve(Units,{2,1}).Num(),1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopDiscoveryTest,"RTS.Coop.Enemy.Discovery",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCoopDiscoveryTest::RunTest(const FString& Parameters)
{
	FCoopBerlinAlarm Alarm;
	TestTrue(TEXT("recon"),Alarm.Aircraft(GetDefault<UGA_ReconFlight>()));
	TestTrue(TEXT("strafe"),Alarm.Aircraft(GetDefault<UGA_AircraftStrafing>()));
	TestTrue(TEXT("bomb"),Alarm.Aircraft(GetDefault<UGA_AircraftBombing>()));
	TestTrue(TEXT("fire"),Alarm.Aircraft(GetDefault<UGA_IncendiaryAirStrike>()));
	Alarm.Overrides.Add(UGA_ReconFlight::StaticClass());
	TestFalse(TEXT("override"),Alarm.Aircraft(GetDefault<UGA_AircraftBombing>()));
	FVector Hit;
	const FVector Radius(-2167,6000,0);
	const FVector Outside(-2167,6001,0);
	const FVector North(30000,-3000,0);
	TestTrue(TEXT("radius"),Alarm.Strip(Radius,Radius,Hit));
	TestTrue(TEXT("halfplane"),Alarm.Strip(North,North,Hit));
	TestFalse(TEXT("outside"),Alarm.Strip(Outside,Outside,Hit));
	TestTrue(TEXT("interior"),Alarm.Strip(FVector(-15000,0,0),FVector(15000,0,0),Hit));
	TestFalse(TEXT("unarmed"),Alarm.Raise({ECoopDiscovery::Aircraft,Hit,0,1,2}));
	Alarm.Watch = 1000;
	TestFalse(TEXT("149.999"),Alarm.Survived(150999,0));
	TestTrue(TEXT("150"),Alarm.Survived(151000,0));
	TestFalse(TEXT("later flee"),Alarm.Survived(151000,1001));
	TestFalse(TEXT("missing"),Alarm.Survived(151000,-1));
	FCoopRunnerProgress Runner{Outside, 1000, 1000};
	TestFalse(TEXT("stationary survivor"), Runner.Sample(Outside, 151000));
	TestFalse(TEXT("vertical settling"), Runner.Sample(Outside + FVector(0, 0, 200), 152000));
	TestTrue(TEXT("recovered"), Runner.Sample(Outside + FVector(200, 0, 0), 153000));
	TestFalse(TEXT("stuck time excluded"), Alarm.Survived(153000, Runner.RunningSince));
	for (int32 Second = 1; Second <= 150; ++Second)
	{
		Runner.Sample(Outside + FVector(200 + Second * 150, 0, 0), 153000 + Second * 1000);
	}
	TestTrue(TEXT("running survivor"), Alarm.Survived(303000, Runner.RunningSince));
	TestFalse(TEXT("stalled again"), Runner.Sample(Runner.LastPosition, 314000));
	TestFalse(TEXT("before"),Alarm.CheckDue(479999));
	auto Quiet = Alarm;
	TestTrue(TEXT("480 seconds"),Quiet.CheckDue(480000));
	TestFalse(TEXT("only once"),Quiet.CheckDue(480001));
	TestTrue(TEXT("alarm"),Alarm.Raise({ECoopDiscovery::Aircraft,Hit,480000,2,2}));
	TestFalse(TEXT("wins same tick"),Alarm.CheckDue(480000));
	TestFalse(TEXT("latched"),Alarm.Raise({ECoopDiscovery::Survivor,Hit,480001,3}));
	TestEqual(TEXT("original seat"),int32(Alarm.Fact.Seat),2);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopQuietTest,"RTS.Coop.Enemy.QuietCheck",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCoopQuietTest::RunTest(const FString& Parameters)
{
	const FCoopPatrolChoice North{TEXT("North"),{1,2},{4,4},20,10,8};
	const FCoopPatrolChoice South{TEXT("South"),{3},{10},10,20,10};
	const FCoopPatrolChoice West{TEXT("West"),{4},{20},1,1,20};
	auto Orders = FCoopQuietOrders::Choose({North,South,West},3,2);
	TestTrue(TEXT("CV then length"),Orders.First == South.Tickets && Orders.Second == North.Tickets);
	Orders = FCoopQuietOrders::Choose({North},3,1);
	TestTrue(TEXT("split"),Orders.First.Num() == 1 && Orders.Second.Num() == 1);
	Orders = FCoopQuietOrders::Choose({South},3,2);
	TestTrue(TEXT("lone"),Orders.First.IsEmpty() && Orders.Second == South.Tickets);
	Orders = FCoopQuietOrders::Choose({North,South},1,2);
	TestTrue(TEXT("one HQ"),Orders.First == South.Tickets && Orders.Second.IsEmpty());
	Orders = FCoopQuietOrders::Choose({},3,1);
	TestTrue(TEXT("no spawn"),Orders.First.IsEmpty() && Orders.Second.IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopScheduleTest,"RTS.Coop.Enemy.Priority",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCoopScheduleTest::RunTest(const FString& Parameters)
{
	TArray<TSharedPtr<FCoopScriptJob>> Jobs;
	for (const auto Kind : {ECoopSource::Repeat,ECoopSource::Muster,ECoopSource::Sortie,ECoopSource::Rail})
	{
		auto Job = MakeShared<FCoopScriptJob>();
		Job->Spec.Kind = Kind;
		Job->Due = 120000;
		Jobs.Add(Job);
	}
	Jobs.Sort(CoopSchedule::Before);
	TestTrue(TEXT("rail first"),Jobs[0]->Spec.Kind == ECoopSource::Rail);
	TestTrue(TEXT("sortie second"),Jobs[1]->Spec.Kind == ECoopSource::Sortie);
	TestTrue(TEXT("muster third"),Jobs[2]->Spec.Kind == ECoopSource::Muster);
	TestTrue(TEXT("repeat last"),Jobs[3]->Spec.Kind == ECoopSource::Repeat);
	--Jobs.Last()->Due;
	Jobs.Sort(CoopSchedule::Before);
	TestTrue(TEXT("older repeat wins"),Jobs[0]->Spec.Kind == ECoopSource::Repeat);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopClaimsTest,"RTS.Coop.Enemy.Claims",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCoopClaimsTest::RunTest(const FString& Parameters)
{
	FCoopUnitClaims Claims;
	FCoopClaim Claim;
	Claim.Charge.CV = 20;
	Claim.Issuer = ECoopIssuer::Army;
	const uint64 Guard = Claims.Allocate(Claim);
	TestEqual(TEXT("placed guards are free"),Claims.ArmyCV,0);
	Claims.Remove(Guard);
	TestEqual(TEXT("free guards give nothing back"),Claims.ArmyCV,0);
	Claim.bPurchased = true;
	const uint64 Paid = Claims.Allocate(Claim);
	TestEqual(TEXT("paid"),Claims.ArmyCV,20);
	Claims.Remove(Paid);
	Claims.Remove(Paid);
	TestEqual(TEXT("cancel once"),Claims.ArmyCV,0);
	Claim.bBound = true;
	Claim.Issuer = ECoopIssuer::ScriptAttack;
	TestFalse(TEXT("no wave takeover"),Claims.Quarantine(Claims.Allocate(Claim)));
	Claim.Issuer = ECoopIssuer::ScriptPatrol;
	const uint64 Patrol = Claims.Allocate(Claim);
	TestFalse(TEXT("no unfenced adoption"),Claims.Adopt(Patrol));
	TestTrue(TEXT("fenced"),Claims.Quarantine(Patrol));
	TestFalse(TEXT("one fence"),Claims.Quarantine(Patrol));
	TestTrue(TEXT("commit"),Claims.Adopt(Patrol));
	TestFalse(TEXT("commit once"),Claims.Adopt(Patrol));
	TestEqual(TEXT("army"),Claims.ArmyCV,20);
	Claims.Remove(Patrol);
	TestEqual(TEXT("death"),Claims.ArmyCV,0);
	return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopResumeRouteTest, "RTS.Coop.Enemy.ResumeRoute",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCoopResumeRouteTest::RunTest(const FString&)
{
	const TArray<FVector> Route = {FVector(1000, 0, 0), FVector(1000, 1000, 0), FVector(3000, 1000, 0)};
	const FVector Goal(5000, 1000, 0);
	const auto Left = [&Route, &Goal](const FVector& From)
	{
		TArray<FVector> Points = Route;
		FCoopRouteWork::SkipPassed(Points, From, Goal);
		return Points;
	};
	TestEqual(TEXT("At the station nothing is passed"), Left(FVector(-500, -500, 0)).Num(), 3);
	TestEqual(TEXT("On the first leg"), Left(FVector(1100, 400, 0)).Num(), 2);
	TestEqual(TEXT("At a corner the next leg leads"), Left(FVector(1000, 1000, 0)).Num(), 1);
	TestEqual(TEXT("On the second leg, at another height"), Left(FVector(2000, 1200, 900)), TArray<FVector>{Route[2]});
	TestEqual(TEXT("Beside the HQ no point is left"), Left(FVector(4900, 1100, 0)).Num(), 0);
	TArray<FVector> Empty;
	FCoopRouteWork::SkipPassed(Empty, Goal, Goal);
	TestTrue(TEXT("Empty route"), Empty.IsEmpty());
	return true;
}

#endif
