// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Missions/Warsaw/Hud/WarsawHudModel.h"

#include "RTS_Survival/Missions/Warsaw/WarsawEngine.h"

#include "Misc/AutomationTest.h"
#include "RTS_Survival/Missions/Warsaw/Checkpoints/WarsawCheckpointRules.h"
#include "RTS_Survival/Missions/Warsaw/Data/WarsawData.h"
#include "RTS_Survival/Missions/Warsaw/Hud/WarsawCueQueue.h"
#include "RTS_Survival/Missions/Warsaw/Hud/WarsawTalk.h"
#include "RTS_Survival/Missions/Warsaw/Parts/WarsawTrucksPart.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace WarsawHudTestsPrivate
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	FWarsawState MakeState(const float HungerClock = 100.f)
	{
		FWarsawState State = WarsawCheckpointRules::MakeFreshState(FWarsawNumbers(), 1);
		State.Clock = 400.f;
		State.HungerClock = HungerClock;
		State.LandingHeldAt = 300.f;
		State.bIsHqDeployed = true;
		State.bIsGrainTruckCaptured = true;
		State.Stage = EWarsawStageId::Pockets;
		return State;
	}

	FWarsawHudModel MakeModel(const FWarsawState& State, const TArray<FWarsawTruck>& Trucks = {})
	{
		constexpr float SecondsToConvoy = 64.2f;
		return WarsawHudModel::Make(
			{State, FWarsawNumbers(), Trucks, SecondsToConvoy, FWarsawState::NotYet});
	}

	FWarsawTruck MakeTruck(const int32 Number, const EWarsawTruckState TruckState,
	                       const EWarsawPocket Pocket = EWarsawPocket::Brewery)
	{
		FWarsawTruck Truck;
		Truck.Number = Number;
		Truck.State = TruckState;
		Truck.Pocket = Pocket;
		return Truck;
	}

	void AddCue(TMap<FName, FWarsawCue>& Cues, const FName Group, const int32 Priority, const int32 Variants = 1,
	            const float RepeatSeconds = 0.f, const EWarsawVariantRule Rule = EWarsawVariantRule::InTurn)
	{
		FWarsawCue& Cue = Cues.Add(Group);
		Cue.Priority = Priority;
		Cue.RepeatSeconds = RepeatSeconds;
		Cue.VariantRule = Rule;
		Cue.Variants.SetNum(Variants);
	}

	FName TakeName(FWarsawCueQueue& Queue, const double Now, const EWarsawSpeaker Speaker = EWarsawSpeaker::Nobody)
	{
		constexpr bool bIsHeld = false;
		const TOptional<FWarsawCuePick> Pick = Queue.Take(Now, Speaker, bIsHeld);
		return Pick.IsSet() ? Pick->Group : FName();
	}

	/** The groups that are due, as one text in order. */
	FString Listen(FWarsawTalk& Talk, const float Clock)
	{
		FString Text;
		for (const FWarsawSaying& Saying : Talk.TakeDue(Clock))
		{
			Text += Saying.Group.ToString() + TEXT(";");
		}
		return Text;
	}

	FWarsawEvent MakeEvent(const EWarsawEventType Type)
	{
		FWarsawEvent Event;
		Event.Type = Type;
		return Event;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWarsawHudPocketsTest, "RTS.Warsaw.Hud.Pockets", WarsawHudTestsPrivate::Flags)

bool FWarsawHudPocketsTest::RunTest(const FString& Parameters)
{
	using namespace WarsawHudTestsPrivate;
	FWarsawState State = MakeState();
	State.GetPocket(EWarsawPocket::Brewery).Food = 0.2f;
	State.GetPocket(EWarsawPocket::Brewery).bIsBlocked = true;
	State.GetPocket(EWarsawPocket::Power).Life = EWarsawPocketLife::Joined;
	State.GetPocket(EWarsawPocket::OldTown).Life = EWarsawPocketLife::Fallen;
	State.GetPocket(EWarsawPocket::OldTown).Food = 0.f;
	const FWarsawHudModel Model = MakeModel(State);
	if (not TestEqual(TEXT("One row per pocket"), Model.Rows.Num(), 3))
	{
		return false;
	}
	TestEqual(TEXT("Food in percent"), Model.Rows[0].FoodPercent, 20);
	TestEqual(TEXT("Both alarms"), WarsawHudModel::GetAlarmText(Model.Rows[0]).ToString(), TEXT("Starving, road blocked"));
	TestEqual(TEXT("Trucks until it joins"), WarsawHudModel::GetProgressText(Model.Rows[0]).ToString(), TEXT("0/3 trucks"));
	TestEqual(TEXT("Joined"), WarsawHudModel::GetProgressText(Model.Rows[1]).ToString(), TEXT("Joined"));
	TestEqual(TEXT("Fallen"), WarsawHudModel::GetProgressText(Model.Rows[2]).ToString(), TEXT("Fallen"));
	TestTrue(TEXT("The dead have no alarm"), WarsawHudModel::GetAlarmText(Model.Rows[2]).IsEmpty());
	TestFalse(TEXT("Hungry times"), Model.bIsCalm);
	TestTrue(TEXT("Calm before the hunger"), MakeModel(MakeState(FWarsawState::NotYet)).bIsCalm);
	TestTrue(TEXT("The same state looks the same"), Model == MakeModel(State));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWarsawHudTrucksTest, "RTS.Warsaw.Hud.Trucks", WarsawHudTestsPrivate::Flags)

bool FWarsawHudTrucksTest::RunTest(const FString& Parameters)
{
	using namespace WarsawHudTestsPrivate;
	FWarsawState State = MakeState();
	FWarsawTruck AtBloom = MakeTruck(3, EWarsawTruckState::WaitsForRoad);
	AtBloom.bWaitsForBloom = true;
	const TArray<FWarsawTruck> Trucks = {
		MakeTruck(1, EWarsawTruckState::Drives, EWarsawPocket::OldTown), MakeTruck(2, EWarsawTruckState::WaitsForRoad), AtBloom,
		MakeTruck(4, EWarsawTruckState::WaitsForLanding), MakeTruck(5, EWarsawTruckState::Drives, EWarsawPocket::None)
	};
	FString Text;
	for (const FWarsawTruckRow& Row : MakeModel(State, Trucks).Trucks)
	{
		Text += FString::Printf(TEXT("%d %s;"), Row.Number, *WarsawHudModel::GetTruckText(Row).ToString());
	}
	TestEqual(TEXT("One line per truck, oldest first"), Text,
	          TEXT("1 On its way;2 Road blocked;3 Purple Death ahead;4 Waits for a landing;5 Nobody left to feed;"));
	TestTrue(TEXT("Its pocket"), MakeModel(State, Trucks).Trucks[0].Pocket == EWarsawPocket::OldTown);
	State.bIsBreached = true;
	TestTrue(TEXT("No trucks after the breach"), MakeModel(State, Trucks).Trucks.IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWarsawHudConvoyTest, "RTS.Warsaw.Hud.Convoys", WarsawHudTestsPrivate::Flags)

bool FWarsawHudConvoyTest::RunTest(const FString& Parameters)
{
	using namespace WarsawHudTestsPrivate;
	FWarsawState State = MakeState();
	State.ConvoysSent = 4;
	State.NextRoad = EWarsawRoad::River;
	FWarsawHudModel Model = MakeModel(State);
	TestTrue(TEXT("The road is a secret"), Model.NextRoad == EWarsawRoad::None);
	TestEqual(TEXT("Convoys left"), Model.ConvoysLeft, 6);
	TestEqual(TEXT("Time"), WarsawHudModel::GetConvoyText(Model).ToString(), TEXT("Convoy in 1:05"));
	State.Sites.Add(EWarsawSite::WeighStation);
	Model = MakeModel(State);
	TestEqual(TEXT("The weigh station tells"), WarsawHudModel::GetConvoyText(Model).ToString(),
	          TEXT("Convoy in 1:05, river road"));
	TestFalse(TEXT("No convoys before the hunger"), MakeModel(MakeState(FWarsawState::NotYet)).bShowsConvoys);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWarsawHudVaultTest, "RTS.Warsaw.Hud.Vault", WarsawHudTestsPrivate::Flags)

bool FWarsawHudVaultTest::RunTest(const FString& Parameters)
{
	using namespace WarsawHudTestsPrivate;
	FWarsawState State = MakeState();
	State.Stage = EWarsawStageId::Citadel;
	State.bIsBreached = true;
	State.VaultTotal = 240.f;
	State.VaultLeft = 150.f;
	const FWarsawHudModel Model = MakeModel(State);
	TestTrue(TEXT("The vault takes the place of the pockets"), Model.Mode == EWarsawHudMode::Vault && Model.Rows.IsEmpty());
	TestEqual(TEXT("Seconds"), Model.VaultSeconds, 150);
	TestTrue(TEXT("One burnt, one burning"), Model.Silos == TArray<int32>({2, 1, 0, 0}));
	TestTrue(TEXT("No marks"), WarsawHudModel::MakeMarks(State, FWarsawNumbers(), {}).IsEmpty());
	// The payout grows at 60 %, so 59.7 % must not read as 60.
	State.VaultTotal = 1000.f;
	State.VaultLeft = 597.f;
	TestEqual(TEXT("0.597 reads as 59 in the result"), State.GetShownSeedPercent(), 59);
	TestEqual(TEXT("0.597 reads as 59 in the tactical map"), MakeModel(State).VaultPercent, 59);
	State.VaultLeft = 600.f;
	TestEqual(TEXT("0.6 reads as 60"), State.GetShownSeedPercent(), 60);
	State.Stage = EWarsawStageId::Ended;
	TestTrue(TEXT("Nothing after the end"), MakeModel(State).Mode == EWarsawHudMode::Hidden);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWarsawHudMarksTest, "RTS.Warsaw.Hud.Marks", WarsawHudTestsPrivate::Flags)

bool FWarsawHudMarksTest::RunTest(const FString& Parameters)
{
	using namespace WarsawHudTestsPrivate;
	const auto Find = [](const TArray<FWarsawMark>& Marks, const TCHAR* const Id)
	{
		const FWarsawMark* const Mark = Marks.FindByPredicate([Id](const FWarsawMark& Row) { return Row.Id == Id; });
		return Mark ? Mark->Icon : EMinimapIconType::None;
	};
	FWarsawState State = MakeState();
	FWarsawRaidClocks Raids;
	Raids.Add(EWarsawRaidTarget::Brewery, State.Clock - 10.f);
	State.GetPocket(EWarsawPocket::Power).bIsBlocked = true;
	State.GetPocket(EWarsawPocket::OldTown).Life = EWarsawPocketLife::Fallen;
	State.Sites.Add(EWarsawSite::AmmoDump);
	TArray<FWarsawMark> Marks = WarsawHudModel::MakeMarks(State, FWarsawNumbers(), Raids);
	TestTrue(TEXT("Raid on its way"), Find(Marks, TEXT("Warsaw_pocket_brewery")) == EMinimapIconType::IncomingWaveBadge);
	TestTrue(TEXT("Road blocked"), Find(Marks, TEXT("Warsaw_pocket_power")) == EMinimapIconType::SupplyFlag_DirectorOfHarvest);
	TestTrue(TEXT("Fallen"), Find(Marks, TEXT("Warsaw_pocket_oldtown")) == EMinimapIconType::None);
	TestTrue(TEXT("Side target"), Find(Marks, TEXT("Warsaw_weigh")) == EMinimapIconType::AttackTarget);
	TestTrue(TEXT("Done"), Find(Marks, TEXT("Warsaw_dump")) == EMinimapIconType::None);
	State.Clock += 1000.f;
	Marks = WarsawHudModel::MakeMarks(State, FWarsawNumbers(), Raids);
	TestTrue(TEXT("The raid is over"), Find(Marks, TEXT("Warsaw_pocket_brewery")) == EMinimapIconType::Objective);
	State.LandingHeldAt = FWarsawState::NotYet;
	Marks = WarsawHudModel::MakeMarks(State, FWarsawNumbers(), {});
	TestTrue(TEXT("No side targets before the landing"), Find(Marks, TEXT("Warsaw_weigh")) == EMinimapIconType::None);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWarsawCueOrderTest, "RTS.Warsaw.Cues.Order", WarsawHudTestsPrivate::Flags)

bool FWarsawCueOrderTest::RunTest(const FString& Parameters)
{
	using namespace WarsawHudTestsPrivate;
	constexpr EWarsawSpeaker Nobody = EWarsawSpeaker::Nobody;
	TMap<FName, FWarsawCue> Cues;
	AddCue(Cues, TEXT("Urgent"), 1);
	AddCue(Cues, TEXT("Front"), 2);
	AddCue(Cues, TEXT("Back"), 3);
	AddCue(Cues, TEXT("Small"), 4);
	AddCue(Cues, TEXT("Answer"), 2);
	FWarsawCueQueue Queue;
	TestTrue(TEXT("Queued"), Queue.Add(Cues, {TEXT("Back")}, 0.0, Nobody) == EWarsawCueAnswer::Queued);
	TestTrue(TEXT("Small talk waits for nobody"), Queue.Add(Cues, {TEXT("Small")}, 0.0, Nobody) == EWarsawCueAnswer::LeftOut);
	TestTrue(TEXT("Unknown"), Queue.Add(Cues, {TEXT("Nothing")}, 0.0, Nobody) == EWarsawCueAnswer::NoRow);
	Queue.Add(Cues, {TEXT("Front")}, 0.0, Nobody);
	TestEqual(TEXT("Not into another voice"), TakeName(Queue, 1.0, EWarsawSpeaker::Other), FName());
	TestFalse(TEXT("Not into a film"), Queue.Take(1.0, Nobody, true).IsSet());
	TestEqual(TEXT("Two before three"), TakeName(Queue, 1.0), FName(TEXT("Front")));
	Queue.AddFollowUp(Cues, TEXT("Answer"), 1.0);
	Queue.Add(Cues, {TEXT("Urgent")}, 2.0, EWarsawSpeaker::Mission);
	TestEqual(TEXT("One cuts in"), TakeName(Queue, 2.0, EWarsawSpeaker::Mission), FName(TEXT("Urgent")));
	TestEqual(TEXT("Nothing cuts one off"), TakeName(Queue, 3.0, EWarsawSpeaker::Mission), FName());
	TestEqual(TEXT("An answer is never late"), TakeName(Queue, 30.0), FName(TEXT("Answer")));
	TestEqual(TEXT("Three came too late"), TakeName(Queue, 30.0), FName());
	Queue.Add(Cues, {TEXT("Urgent")}, 40.0, Nobody);
	TestEqual(TEXT("One is never late"), TakeName(Queue, 90.0), FName(TEXT("Urgent")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWarsawCueRepeatTest, "RTS.Warsaw.Cues.RepeatsAndVariants", WarsawHudTestsPrivate::Flags)

bool FWarsawCueRepeatTest::RunTest(const FString& Parameters)
{
	using namespace WarsawHudTestsPrivate;
	constexpr EWarsawSpeaker Nobody = EWarsawSpeaker::Nobody;
	constexpr bool bIsHeld = false;
	TMap<FName, FWarsawCue> Cues;
	AddCue(Cues, TEXT("Turn"), 2, 2, 60.f);
	AddCue(Cues, TEXT("Once"), 2);
	Cues[TEXT("Once")].bOncePerMatch = true;
	AddCue(Cues, TEXT("Warsaw_Delivered_Power"), 3, 3, 0.f, EWarsawVariantRule::ByDeliveries);
	AddCue(Cues, TEXT("Warsaw_Fallen_Power"), 3);
	FWarsawCueQueue Queue;
	for (int32 Round = 0; Round < 3; ++Round)
	{
		const double Now = 100.0 * Round;
		Queue.Add(Cues, {TEXT("Turn")}, Now, Nobody);
		TestTrue(TEXT("Too soon"), Queue.Add(Cues, {TEXT("Turn")}, Now + 30.0, Nobody) == EWarsawCueAnswer::AlreadySaid);
		const TOptional<FWarsawCuePick> Pick = Queue.Take(Now, Nobody, bIsHeld);
		TestTrue(TEXT("In turn"), Pick.IsSet() && Pick->Variant == Round % 2);
	}
	Queue.Add(Cues, {TEXT("Once")}, 1000.0, Nobody);
	TestEqual(TEXT("Dropped"), TakeName(Queue, 1020.0), FName());
	TestTrue(TEXT("Nobody heard it"), Queue.Add(Cues, {TEXT("Once")}, 1021.0, Nobody) == EWarsawCueAnswer::Queued);
	TestEqual(TEXT("Heard"), TakeName(Queue, 1021.0), FName(TEXT("Once")));
	TestTrue(TEXT("Once per match"), Queue.Add(Cues, {TEXT("Once")}, 9000.0, Nobody) == EWarsawCueAnswer::AlreadySaid);
	for (const int32 Trucks : {1, 2, 3, 7})
	{
		Queue.Add(Cues, {TEXT("Warsaw_Delivered_Power"), Trucks}, 9000.0 + Trucks, Nobody);
		const TOptional<FWarsawCuePick> Pick = Queue.Take(9000.0 + Trucks, Nobody, bIsHeld);
		TestTrue(TEXT("Warmer with every truck"), Pick.IsSet() && Pick->Variant == FMath::Min(Trucks, 3) - 1);
	}
	Queue.Add(Cues, {TEXT("Warsaw_Delivered_Power"), 3}, 9100.0, Nobody);
	Queue.Add(Cues, {TEXT("Warsaw_Fallen_Power")}, 9100.0, Nobody);
	Queue.DropPocket(EWarsawPocket::Power);
	TestEqual(TEXT("Only the fall is told"), TakeName(Queue, 9100.0), FName(TEXT("Warsaw_Fallen_Power")));
	TestEqual(TEXT("Silence"), TakeName(Queue, 9100.0), FName());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWarsawTalkEventsTest, "RTS.Warsaw.Talk.Events", WarsawHudTestsPrivate::Flags)

bool FWarsawTalkEventsTest::RunTest(const FString& Parameters)
{
	using namespace WarsawHudTestsPrivate;
	FWarsawState State = MakeState();
	FWarsawTalk Talk;
	Talk.Begin(FWarsawNumbers(), State, {});
	Talk.Watch(State, {});
	TestEqual(TEXT("A checkpoint does not report the past"), Listen(Talk, State.Clock), FString());

	FWarsawEvent Convoy = MakeEvent(EWarsawEventType::ConvoyDeparts);
	Convoy.Road = EWarsawRoad::South;
	Convoy.Number = 1;
	Talk.Hear(Convoy, State);
	TestEqual(TEXT("Convoy"), Listen(Talk, State.Clock), TEXT("Warsaw_Convoy_South;"));
	FWarsawEvent Road = MakeEvent(EWarsawEventType::RoadChosen);
	Road.Road = EWarsawRoad::River;
	Road.Number = 2;
	Talk.Hear(Road, State);
	TestEqual(TEXT("Not our weigh station"), Listen(Talk, State.Clock), FString());
	State.Sites.Add(EWarsawSite::WeighStation);
	Talk.Hear(Road, State);
	Convoy.Road = EWarsawRoad::River;
	Convoy.Number = 2;
	Talk.Hear(Convoy, State);
	TestEqual(TEXT("Told once, ahead"), Listen(Talk, State.Clock), TEXT("Warsaw_Weigh_NextRiver;"));

	Talk.Hear(MakeEvent(EWarsawEventType::LateDivisionCalled), State);
	State.Sites.Add(EWarsawSite::RailJunction);
	Talk.Hear(MakeEvent(EWarsawEventType::LateDivisionCalled), State);
	TestEqual(TEXT("Late division"), Listen(Talk, State.Clock), TEXT("Warsaw_Division_Called;Warsaw_Division_Delayed;"));
	FWarsawEvent Silo = MakeEvent(EWarsawEventType::SiloBurnt);
	Silo.Number = 2;
	Talk.Hear(Silo, State);
	TestEqual(TEXT("Silo"), Listen(Talk, State.Clock), TEXT("Warsaw_Silo_2;"));
	Talk.NoteSaid(TEXT("Warsaw_Battery"), State);
	TestEqual(TEXT("Not yet"), Listen(Talk, State.Clock + 7.f), FString());
	TestEqual(TEXT("How to silence the guns"), Listen(Talk, State.Clock + 8.f), TEXT("Warsaw_Battery_HowTo;"));
	State.Stage = EWarsawStageId::Citadel;
	Talk.Watch(State, {});
	TestEqual(TEXT("The dump is named before the assault"), Listen(Talk, State.Clock + 8.f), TEXT("Warsaw_Battery_HowTo;"));
	State.bIsNearCitadel = true;
	Talk.Watch(State, {});
	TestEqual(TEXT("Not a second time"), Listen(Talk, State.Clock + 8.f), TEXT("Warsaw_Citadel_Warning;"));
	TestEqual(TEXT("No helpers"), FWarsawTalk::GetFollowUp(TEXT("Warsaw_Citadel_Warning"), State), FName());
	State.GetPocket(EWarsawPocket::Power).Life = EWarsawPocketLife::Joined;
	TestEqual(TEXT("Helpers"), FWarsawTalk::GetFollowUp(TEXT("Warsaw_Citadel_Warning"), State),
	          FName(TEXT("Warsaw_Citadel_Buckets")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWarsawTalkPocketsTest, "RTS.Warsaw.Talk.Pockets", WarsawHudTestsPrivate::Flags)

bool FWarsawTalkPocketsTest::RunTest(const FString& Parameters)
{
	using namespace WarsawHudTestsPrivate;
	FWarsawState State = MakeState();
	FWarsawTalk Talk;
	Talk.Begin(FWarsawNumbers(), State, {});
	const auto Watch = [&Talk, &State](const FWarsawTalkFacts& Facts)
	{
		Talk.Watch(State, Facts);
		return Listen(Talk, State.Clock);
	};
	State.GetPocket(EWarsawPocket::Brewery).Food = 0.24f;
	State.GetPocket(EWarsawPocket::Power).Food = 0.2f;
	TestEqual(TEXT("Only the emptier one speaks"), Watch({}), TEXT("Warsaw_Hungry_Power;"));
	TestEqual(TEXT("Once"), Watch({}), FString());
	State.GetPocket(EWarsawPocket::Power).Food = 0.09f;
	TestEqual(TEXT("Nearly out"), Watch({}), TEXT("Warsaw_Starving_Power;"));
	State.GetPocket(EWarsawPocket::Power).Food = 0.5f;
	TestEqual(TEXT("Now the other one is the emptiest"), Watch({}), TEXT("Warsaw_Hungry_Brewery;"));
	State.GetPocket(EWarsawPocket::OldTown).bIsBlocked = true;
	TestEqual(TEXT("Dug in"), Watch({}), TEXT("Warsaw_DugIn_OldTown;"));
	State.GetPocket(EWarsawPocket::OldTown).bIsBlocked = false;
	TestEqual(TEXT("Road clear"), Watch({}), TEXT("Warsaw_RoadClear;"));

	FWarsawEvent Raid = MakeEvent(EWarsawEventType::RaidDeparts);
	Raid.Raid = EWarsawRaidTarget::OldTown;
	Raid.Pocket = EWarsawPocket::OldTown;
	FWarsawTalkFacts Facts;
	Facts.EnemiesAt.Add(EWarsawRaidTarget::OldTown, 4);
	TestEqual(TEXT("A post near the goal"), Watch(Facts), FString());
	Talk.Hear(Raid, State);
	TestEqual(TEXT("The post is not the raid"), Watch(Facts), FString());
	Facts.EnemiesAt.Add(EWarsawRaidTarget::OldTown, 1);
	TestEqual(TEXT("On its way"), Watch(Facts), FString());
	Facts.EnemiesAt.Add(EWarsawRaidTarget::OldTown, 3);
	TestEqual(TEXT("Arrived"), Watch(Facts), TEXT("Warsaw_Attack_OldTown;"));
	TestEqual(TEXT("Told once"), Watch(Facts), FString());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWarsawTalkTrucksTest, "RTS.Warsaw.Talk.Trucks", WarsawHudTestsPrivate::Flags)

bool FWarsawTalkTrucksTest::RunTest(const FString& Parameters)
{
	using namespace WarsawHudTestsPrivate;
	FWarsawNumbers Numbers;
	FWarsawState State = WarsawCheckpointRules::MakeFreshState(Numbers, 1);
	FWarsawTalkFacts Facts;
	FWarsawTalk Talk;
	Talk.Begin(Numbers, State, Facts);
	const auto Watch = [&Talk, &State, &Facts]()
	{
		Talk.Watch(State, Facts);
		return Listen(Talk, State.Clock);
	};
	State.bIsHqDeployed = true;
	TestEqual(TEXT("Contact waits"), Watch(), FString());
	State.Clock = 8.f;
	TestEqual(TEXT("Contact"), Watch(), TEXT("Warsaw_Contact_1;"));
	State.bIsGrainTruckCaptured = true;
	Facts.Trucks.Add(1, EWarsawPocket::Power);
	TestEqual(TEXT("The truck of Praga has its own line"), Watch(), TEXT("Warsaw_GrainTruck_Taken;"));
	State.Clock = 300.f;
	TestEqual(TEXT("No reminder"), Watch(), FString());
	State.HungerClock = 100.f;
	State.ConvoysSent = 1;
	Facts.Trucks.Remove(1);
	State.GetPocket(EWarsawPocket::Brewery).Trucks = 1;
	TestEqual(TEXT("Delivered is not lost"), Watch(), FString());
	Facts.Trucks.Add(2, EWarsawPocket::OldTown);
	TestEqual(TEXT("Convoy truck"), Watch(), TEXT("Warsaw_Truck_To_OldTown;"));
	Facts.TrucksAtBlockedRoads.Add(2);
	TestEqual(TEXT("The dug-in raid is told first"), Watch(), FString());
	State.Clock = 306.f;
	TestEqual(TEXT("Blocked"), Watch(), TEXT("Warsaw_Truck_Blocked;"));
	State.Clock = 316.f;
	TestEqual(TEXT("The Director answers, Zawada too"), Watch(), TEXT("Warsaw_Trust_1;Warsaw_Director_Ration;"));
	Facts.Trucks.Reset();
	Facts.TrucksAtBlockedRoads.Reset();
	TestEqual(TEXT("Lost"), Watch(), TEXT("Warsaw_Truck_Lost;"));
	Talk.ExpectTrucks(1);
	Facts.Trucks.Add(3, EWarsawPocket::Brewery);
	TestEqual(TEXT("A truck of the checkpoint is no news"), Watch(), FString());
	State.ConvoysSent = Numbers.ConvoyCount;
	Facts.RunningConvoys = 1;
	TestEqual(TEXT("The last one still drives"), Watch(), FString());
	Facts.RunningConvoys = 0;
	TestEqual(TEXT("Over"), Watch(), TEXT("Warsaw_Convoys_Over;"));
	return true;
}

#endif
