// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Missions/Velbert/Rules/VelbertRules.h"

#include "Misc/AutomationTest.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingLayout/TrainingLayoutDataAsset.h"
#include "RTS_Survival/Missions/Velbert/Checkpoints/VelbertCheckpointRules.h"
#include "RTS_Survival/Missions/Velbert/Data/VelbertData.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace VelbertRepairTestsPrivate
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr float SecondsPerTank = 300.f;

	/** No planes, no guns: only the mills count here. */
	FVelbertRules MakeRules(const FVelbertCheckpoint& Checkpoint)
	{
		FVelbertNumbers Numbers;
		constexpr float Never = 1.0e6f;
		Numbers.Flights.FirstSeconds = Never;
		Numbers.Conviction.EmptyPerSecond = 0.f;
		Numbers.Conviction.PatienceSeconds = Never;
		FVelbertRules Rules;
		Rules.Start(Numbers, VelbertCheckpointRules::MakeState(Numbers, Checkpoint));
		return Rules;
	}

	FVelbertRules MakeRules()
	{
		FVelbertCheckpoint Checkpoint;
		Checkpoint.Stage = EVelbertStageId::Lie1;
		return MakeRules(Checkpoint);
	}

	int32 Count(const TArray<FVelbertEvent>& Events, const EVelbertEventType Type)
	{
		return Events.FilterByPredicate([Type](const FVelbertEvent& Event) { return Event.Type == Type; }).Num();
	}

	bool GetIsOnAnyMenu(const FTrainingLayoutFaction& Menus, const FTrainingOption& Tank)
	{
		for (const TPair<ENomadicSubtype, FTrainingLayoutBuilding>& Building : Menus.Buildings)
		{
			for (const FTrainingLayoutSubSection& Tab : Building.Value.SubSections)
			{
				const bool bIsHere = Tab.Slots.ContainsByPredicate(
					[&Tank](const FTrainingLayoutSlot& Slot) { return Slot.ToTrainingOption() == Tank; });
				if (bIsHere)
				{
					return true;
				}
			}
		}
		return false;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVelbertRepairPointsTest, "RTS.Velbert.Repair.Points", VelbertRepairTestsPrivate::Flags)

bool FVelbertRepairPointsTest::RunTest(const FString& Parameters)
{
	using namespace VelbertRepairTestsPrivate;
	FVelbertRules Rules = MakeRules();
	TestEqual(TEXT("Three lit mills"), Rules.GetRepairRate(), 3.f);
	Rules.Advance(SecondsPerTank - 1.f);
	TestEqual(TEXT("Not before 900 points"), Count(Rules.TakeEvents(), EVelbertEventType::TankRepaired), 0);
	Rules.Advance(1.f);
	TestEqual(TEXT("The first tank after five minutes"), Count(Rules.TakeEvents(), EVelbertEventType::TankRepaired), 1);
	TestEqual(TEXT("The next one starts at zero"), Rules.GetRepairShare(), 0.f);
	Rules.NoteMillLost(0);
	TestEqual(TEXT("A dead mill adds nothing"), Rules.GetRepairRate(), 2.f);
	Rules.Advance(SecondsPerTank);
	TestEqual(TEXT("Two mills need longer"), Rules.GetState().Repair.TanksDone, 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVelbertRepairBlackoutTest, "RTS.Velbert.Repair.Blackout", VelbertRepairTestsPrivate::Flags)

bool FVelbertRepairBlackoutTest::RunTest(const FString& Parameters)
{
	using namespace VelbertRepairTestsPrivate;
	FVelbertRules Rules = MakeRules();
	Rules.Advance(100.f);
	Rules.OrderBlackout(true);
	constexpr float SwitchSeconds = 5.f;
	Rules.Advance(SwitchSeconds);
	const float Before = Rules.GetState().Repair.Points;
	Rules.Advance(SecondsPerTank);
	TestEqual(TEXT("Nothing in the dark"), Rules.GetState().Repair.Points, Before);
	TestEqual(TEXT("Told once"), Count(Rules.TakeEvents(), EVelbertEventType::RepairPaused), 1);
	Rules.OrderBlackout(false);
	Rules.Advance(SwitchSeconds);
	TestTrue(TEXT("Goes on in the light"), Rules.GetState().Repair.Points > Before);
	Rules.OrderBlackout(true);
	Rules.Advance(SwitchSeconds);
	TestEqual(TEXT("Not told again"), Count(Rules.TakeEvents(), EVelbertEventType::RepairPaused), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVelbertRepairEndTest, "RTS.Velbert.Repair.End", VelbertRepairTestsPrivate::Flags)

bool FVelbertRepairEndTest::RunTest(const FString& Parameters)
{
	using namespace VelbertRepairTestsPrivate;
	FVelbertRules Rules = MakeRules();
	const int32 Most = Rules.GetNumbers().Repair.MostTanks;
	Rules.Advance(SecondsPerTank * (Most + 2));
	TestEqual(TEXT("At most six"), Rules.GetState().Repair.TanksDone, Most);
	TestTrue(TEXT("Then it is over"), Rules.GetIsRepairOver());
	FVelbertCheckpoint Going;
	Going.Stage = EVelbertStageId::GoHome;
	Going.ColumnIn = 60.f;
	Going.RepairPoints = 890.f;
	FVelbertRules Home = MakeRules(Going);
	Home.Advance(5.f);
	TestEqual(TEXT("Still works before the column comes"), Home.GetState().Repair.TanksDone, 1);
	Home.Advance(60.f);
	TestTrue(TEXT("Stops when the column is there"), Home.GetIsRepairOver());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVelbertRepairOwedTest, "RTS.Velbert.Repair.Owed", VelbertRepairTestsPrivate::Flags)

bool FVelbertRepairOwedTest::RunTest(const FString& Parameters)
{
	FVelbertState State;
	State.Stage = EVelbertStageId::GoHome;
	TestTrue(TEXT("Before the column comes a tank drives out"), FVelbertRules::GetMayTankLeave(State));
	State.Column.bIsOnMap = true;
	TestFalse(TEXT("Not in front of the column"), FVelbertRules::GetMayTankLeave(State));
	State.bIsLieBroken = true;
	TestTrue(TEXT("When the lie is broken nobody hides any more"), FVelbertRules::GetMayTankLeave(State));
	State.bIsLieBroken = false;
	State.Column.bIsOnMap = false;
	State.Column.bIsGone = true;
	TestTrue(TEXT("When the column has left it comes after all"), FVelbertRules::GetMayTankLeave(State));
	State.Stage = EVelbertStageId::Ended;
	TestFalse(TEXT("The end"), FVelbertRules::GetMayTankLeave(State));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVelbertRepairCheckpointTest, "RTS.Velbert.Repair.Checkpoint", VelbertRepairTestsPrivate::Flags)

bool FVelbertRepairCheckpointTest::RunTest(const FString& Parameters)
{
	using namespace VelbertRepairTestsPrivate;
	FVelbertCheckpoint Checkpoint;
	Checkpoint.Stage = EVelbertStageId::Lie2;
	Checkpoint.RepairPoints = 450.f;
	Checkpoint.TanksRepaired = 2;
	FVelbertRules Rules = MakeRules(Checkpoint);
	TestEqual(TEXT("Half done"), Rules.GetRepairShare(), 0.5f);
	Rules.Advance(SecondsPerTank / 2.f);
	const TArray<FVelbertEvent> Events = Rules.TakeEvents();
	const FVelbertEvent* const Tank = Events.FindByPredicate([](const FVelbertEvent& Event) { return Event.Type == EVelbertEventType::TankRepaired; });
	TestTrue(TEXT("The third comes after half the time"), Tank && Tank->Number == 3);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVelbertRepairMenuTest, "RTS.Velbert.Repair.OnTheMenu", VelbertRepairTestsPrivate::Flags)

bool FVelbertRepairMenuTest::RunTest(const FString& Parameters)
{
	using namespace VelbertRepairTestsPrivate;
	const UVelbertForces* const Forces = LoadObject<UVelbertForces>(
		nullptr, TEXT("/Game/RTS_Survival/Maps/GerMissions/Ger_Velbert/DA_Velbert_Forces.DA_Velbert_Forces"));
	const UTrainingLayoutDataAsset* const Menus = GetDefault<UTrainingLayoutDataAsset>();
	if (not TestNotNull(TEXT("DA_Velbert_Forces"), Forces) || not TestTrue(TEXT("Rows"), Forces->RepairedTanks.Num() > 0))
	{
		return false;
	}
	const int32 Most = FVelbertRepairNumbers().MostTanks;
	for (const TPair<ERTSFaction, FVelbertUnits>& Row : Forces->RepairedTanks)
	{
		const FTrainingLayoutFaction* const Menu = Menus->FactionLayouts.Find(Row.Key);
		TestEqual(TEXT("One tank for every number"), Row.Value.Units.Num(), Most);
		if (not TestNotNull(TEXT("Menus of the division"), Menu))
		{
			continue;
		}
		for (const FEnemyPlacementUnit& Tank : Row.Value.Units)
		{
			const FTrainingOption Option = Tank.ToTrainingOption();
			TestTrue(FString::Printf(TEXT("%s is on a menu"), *Option.GetTrainingName()), GetIsOnAnyMenu(*Menu, Option));
		}
	}
	return true;
}

#endif
