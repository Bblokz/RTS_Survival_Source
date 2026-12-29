// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Missions/Velbert/Rules/VelbertRules.h"

#include "Misc/AutomationTest.h"
#include "RTS_Survival/Missions/Velbert/Checkpoints/VelbertCheckpointRules.h"
#include "RTS_Survival/Missions/Velbert/Stages/VelbertStage.h"
#include "RTS_Survival/Missions/Velbert/Data/VelbertData.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace VelbertRulesTestsPrivate
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr int32 RowLine = 4;

	/** Places and lines of layout C: x north, y east, cm. */
	FVelbertNumbers MakeNumbers()
	{
		FVelbertNumbers Numbers;
		Numbers.Places = {FVector2D(-4400.0, -30000.0), FVector2D(-400.0, -10800.0), FVector2D(4200.0, 11200.0), FVector2D(11000.0, 32000.0),
		                  FVector2D(22400.0, -12400.0), FVector2D(22400.0, 8200.0), FVector2D(24600.0, 30800.0)};
		Numbers.Guns.Places = {FVector2D(24500.0, -21000.0), FVector2D(26400.0, 1000.0), FVector2D(28600.0, 26200.0)};
		const auto AddLine = [&Numbers](const TArray<FVector2D>& Points) { Numbers.Flights.Lines.AddDefaulted_GetRef().Points = Points; };
		AddLine({FVector2D(6000.0, -37400.0), FVector2D(-4400.0, -30000.0), FVector2D(-29000.0, -20000.0)});
		AddLine({FVector2D(29600.0, -25000.0), FVector2D(-400.0, -10800.0), FVector2D(-29000.0, -6000.0)});
		AddLine({FVector2D(29600.0, 6000.0), FVector2D(4200.0, 11200.0), FVector2D(-29000.0, 15000.0)});
		AddLine({FVector2D(29600.0, 23000.0), FVector2D(11000.0, 32000.0), FVector2D(-29000.0, 34000.0)});
		AddLine({FVector2D(-6000.0, -37400.0), FVector2D(9800.0, 37400.0)});
		const auto AddStage = [&Numbers](const EVelbertStageId Stage, const TArray<int32>& Lines)
		{
			FVelbertStageFlights& Row = Numbers.Flights.Stages.AddDefaulted_GetRef();
			Row.Stage = Stage;
			Row.Lines = Lines;
		};
		AddStage(EVelbertStageId::DarkStart, {0});
		AddStage(EVelbertStageId::Lie1, {1, RowLine, 0});
		AddStage(EVelbertStageId::Lie2, {2, RowLine});
		AddStage(EVelbertStageId::Lie3, {3, RowLine});
		AddStage(EVelbertStageId::GoHome, {0});
		return Numbers;
	}

	FVelbertRules MakeRules()
	{
		FVelbertRules Rules;
		const FVelbertNumbers Numbers = MakeNumbers();
		Rules.Start(Numbers, VelbertCheckpointRules::MakeFreshState(Numbers));
		return Rules;
	}

	FVelbertRules MakeRulesAt(const EVelbertStageId Stage)
	{
		FVelbertRules Rules;
		const FVelbertNumbers Numbers = MakeNumbers();
		FVelbertCheckpoint Checkpoint;
		Checkpoint.Stage = Stage;
		Checkpoint.Clock = 600.f;
		Checkpoint.Sites = {EVelbertSite::ControlBunker};
		Rules.Start(Numbers, VelbertCheckpointRules::MakeState(Numbers, Checkpoint));
		return Rules;
	}

	TArray<FVelbertEvent> Pick(const TArray<FVelbertEvent>& Events, const EVelbertEventType Type)
	{
		return Events.FilterByPredicate([Type](const FVelbertEvent& Event) { return Event.Type == Type; });
	}

	FString Describe(const TArray<FVelbertEvent>& Events)
	{
		FString Text;
		for (const FVelbertEvent& Event : Events)
		{
			Text += FString::Printf(TEXT("%d/%d/%d/%.1f;"), static_cast<int32>(Event.Type), static_cast<int32>(Event.Place), Event.Number, Event.Value);
		}
		return Text;
	}

	/** @return How long the active lie lasts when nothing changes; negative when it still stands after the limit. */
	float MeasureFall(FVelbertRules& Rules, const float Limit)
	{
		constexpr float LookSeconds = 1.f;
		const EVelbertStageId Stage = Rules.GetState().Stage;
		for (float Seconds = 0.f; Seconds < Limit; Seconds += LookSeconds)
		{
			if (Rules.GetState().Stage != Stage)
			{
				return Seconds;
			}
			Rules.Advance(LookSeconds);
		}
		return FVelbertState::NotYet;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVelbertGlowTest, "RTS.Velbert.Rules.Glow", VelbertRulesTestsPrivate::Flags)

bool FVelbertGlowTest::RunTest(const FString& Parameters)
{
	using namespace VelbertRulesTestsPrivate;
	FVelbertRules Rules = MakeRulesAt(EVelbertStageId::Lie1);
	TestEqual(TEXT("The lit valley"), Rules.GetGlow(EVelbertPlace::Workshop), 60.f);
	Rules.OrderBlackout(true);
	Rules.Advance(2.5f);
	TestEqual(TEXT("The switch takes its time"), Rules.GetGlow(EVelbertPlace::Workshop), 60.f);
	Rules.Advance(1.f);
	TestEqual(TEXT("The dark valley"), Rules.GetGlow(EVelbertPlace::Workshop), 5.f);
	TestEqual(TEXT("A lie that is off"), Rules.GetGlow(EVelbertPlace::Lie1), 0.f);
	TestTrue(TEXT("The switch works"), Rules.SwitchLie(0, true));
	TestEqual(TEXT("Ring and two dummies"), Rules.GetGlow(EVelbertPlace::Lie1), 60.f);
	TestTrue(TEXT("A third one"), Rules.RaiseDummy(0, 1));
	TestFalse(TEXT("Not twice on one plot"), Rules.RaiseDummy(0, 1));
	TestEqual(TEXT("Ring and three dummies"), Rules.GetGlow(EVelbertPlace::Lie1), 80.f);
	Rules.NoteDummyBurnt(0, 0);
	TestEqual(TEXT("A burnt one is dark"), Rules.GetGlow(EVelbertPlace::Lie1), 60.f);
	Rules.SetBasketLit(0, true);
	TestEqual(TEXT("A fire basket outshines them all"), Rules.GetGlow(EVelbertPlace::Basket1), 120.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVelbertPanelTest, "RTS.Velbert.Rules.Panel", VelbertRulesTestsPrivate::Flags)

bool FVelbertPanelTest::RunTest(const FString& Parameters)
{
	using namespace VelbertRulesTestsPrivate;
	FVelbertRules Rules = MakeRules();
	TestFalse(TEXT("No panel without the bunker"), Rules.SwitchLie(0, true));
	TestFalse(TEXT("No dummy without the bunker"), Rules.RaiseDummy(0, 1));
	Rules.NoteSiteDone(EVelbertSite::ControlBunker);
	TestEqual(TEXT("The bunker starts lie 1"), Rules.GetState().Stage, EVelbertStageId::Lie1);
	TestTrue(TEXT("Then the panel works"), Rules.SwitchLie(0, true));
	Rules.SetConviction(0, 100.f);
	Rules.Advance(0.5f);
	TestFalse(TEXT("A fallen lie has no switch"), Rules.SwitchLie(0, true));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVelbertFlightTest, "RTS.Velbert.Rules.Flight", VelbertRulesTestsPrivate::Flags)

bool FVelbertFlightTest::RunTest(const FString& Parameters)
{
	using namespace VelbertRulesTestsPrivate;
	FVelbertRules Rules = MakeRules();
	Rules.Advance(154.f);
	TestEqual(TEXT("Nothing known before 25 s"), Pick(Rules.TakeEvents(), EVelbertEventType::FlightAnnounced).Num(), 0);
	Rules.Advance(2.f);
	TestEqual(TEXT("Announced 25 s before"), Pick(Rules.TakeEvents(), EVelbertEventType::FlightAnnounced).Num(), 1);
	Rules.Advance(40.f);
	TArray<FVelbertEvent> Events = Rules.TakeEvents();
	TestEqual(TEXT("The lit workshop is seen"), Pick(Events, EVelbertEventType::PlaceReported).Num(), 1);
	TestEqual(TEXT("And taken as target"), Pick(Events, EVelbertEventType::SalvoAimed).Num(), 1);

	FVelbertRules Dark = MakeRules();
	Dark.OrderBlackout(true);
	Dark.Advance(200.f);
	Events = Dark.TakeEvents();
	TestEqual(TEXT("The plane came"), Pick(Events, EVelbertEventType::FlightOver).Num(), 1);
	TestEqual(TEXT("A dark valley is not seen"), Pick(Events, EVelbertEventType::PlaceReported).Num(), 0);
	TestEqual(TEXT("And no shell falls"), Pick(Events, EVelbertEventType::SalvoAimed).Num(), 0);

	FVelbertRules Watched = MakeRules();
	Watched.NoteSiteDone(EVelbertSite::ObservationPost);
	Watched.Advance(96.f);
	TestEqual(TEXT("The post knows it 60 s earlier"), Pick(Watched.TakeEvents(), EVelbertEventType::FlightAnnounced).Num(), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVelbertTargetTest, "RTS.Velbert.Rules.Target", VelbertRulesTestsPrivate::Flags)

bool FVelbertTargetTest::RunTest(const FString& Parameters)
{
	using namespace VelbertRulesTestsPrivate;
	const EVelbertPlace Lies[] = {EVelbertPlace::Lie1, EVelbertPlace::Lie2, EVelbertPlace::Lie3};
	FVelbertRules Rules = MakeRulesAt(EVelbertStageId::Lie1);
	TestTrue(TEXT("Workshop from place 1"), Rules.GetIsInReach(EVelbertPlace::Workshop, 0));
	for (int32 Index = 0; Index < FVelbertState::LieCount; ++Index)
	{
		TestTrue(TEXT("Every lie from its own place"), Rules.GetIsInReach(Lies[Index], Index));
		TestEqual(TEXT("The workshop only from the first"), Rules.GetIsInReach(EVelbertPlace::Workshop, Index), Index == 0);
	}
	TestFalse(TEXT("Lie 3 not from place 2"), Rules.GetIsInReach(EVelbertPlace::Lie3, 1));

	(void)Rules.SwitchLie(0, true);
	TMap<EVelbertPlace, float> Reports = Rules.PredictReports(RowLine);
	TestEqual(TEXT("The long line sees both"), Reports.Num(), 2);
	TestEqual(TEXT("Equally bright: the lie"), Rules.ChooseTarget(Reports), EVelbertPlace::Lie1);
	Rules.NoteDummyBurnt(0, 0);
	Reports = Rules.PredictReports(RowLine);
	TestEqual(TEXT("A weak lie does not cover the lit valley"), Rules.ChooseTarget(Reports), EVelbertPlace::Workshop);
	Rules.OrderBlackout(true);
	Rules.Advance(4.f);
	Reports = Rules.PredictReports(RowLine);
	TestEqual(TEXT("In the dark even a weak lie does"), Rules.ChooseTarget(Reports), EVelbertPlace::Lie1);

	FVelbertRules Later = MakeRulesAt(EVelbertStageId::Lie2);
	TestEqual(TEXT("Out of reach is no target"), Later.ChooseTarget({{EVelbertPlace::Workshop, 60.f}}), EVelbertPlace::None);
	Later.SetBasketLit(1, true);
	(void)Later.SwitchLie(1, true);
	TestEqual(TEXT("The basket draws the guns"), Later.ChooseTarget(Later.PredictReports(2)), EVelbertPlace::Basket2);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVelbertRangeTest, "RTS.Velbert.Rules.Range", VelbertRulesTestsPrivate::Flags)

bool FVelbertRangeTest::RunTest(const FString& Parameters)
{
	using namespace VelbertRulesTestsPrivate;
	// Only the southern pad reaches the first mill, 302 m away; from the middle of the gun place it is 309 m.
	const FVector2D FirstMill(-4400.0, -34400.0);
	FVelbertNumbers Numbers = MakeNumbers();
	Numbers.Guns.Places[0] = FVector2D(23800.0, -21800.0);
	Numbers.Mills = {FirstMill, FVector2D(-4400.0, -30000.0), FVector2D(-4400.0, -25700.0)};
	const auto StartLie1 = [&Numbers](const int32 LostMills)
	{
		FVelbertCheckpoint Checkpoint;
		Checkpoint.Stage = EVelbertStageId::Lie1;
		Checkpoint.Clock = 600.f;
		FVelbertRules Rules;
		FVelbertState State = VelbertCheckpointRules::MakeState(Numbers, Checkpoint);
		for (int32 Mill = 1; Mill <= LostMills; ++Mill)
		{
			State.LostMills[FVelbertState::MillCount - Mill] = true;
		}
		Rules.Start(Numbers, State);
		return Rules;
	};
	const TMap<EVelbertPlace, float> Reports = {{EVelbertPlace::Workshop, 60.f}, {EVelbertPlace::Lie1, 20.f}, {EVelbertPlace::Lie3, 120.f}};

	TestFalse(TEXT("From the middle alone the first mill is too far"), StartLie1(0).GetIsSpotInReach(FirstMill, 0));
	TestEqual(TEXT("The brightest is out of range, the next one is taken"), StartLie1(0).ChooseTarget(Reports), EVelbertPlace::Workshop);
	TestEqual(TEXT("Only a mill out of range stands: the dimmer lie"), StartLie1(2).ChooseTarget(Reports), EVelbertPlace::Lie1);
	TestEqual(TEXT("Nothing in range, no target"), StartLie1(2).ChooseTarget({{EVelbertPlace::Workshop, 60.f}}), EVelbertPlace::None);

	Numbers.Guns.Pads = {FVector2D(23600.0, -23200.0), FVector2D(23950.0, -21800.0), FVector2D(23600.0, -20400.0)};
	TestTrue(TEXT("One howitzer reaches the first mill"), StartLie1(0).GetIsSpotInReach(FirstMill, 0));
	TestEqual(TEXT("So the last mill is a target"), StartLie1(2).ChooseTarget(Reports), EVelbertPlace::Workshop);
	FVelbertRules Hurt = StartLie1(2);
	Hurt.NoteGunLost(1);
	TestTrue(TEXT("Another dead howitzer changes nothing"), Hurt.GetIsSpotInReach(FirstMill, 0));
	Hurt.NoteGunLost(0);
	TestFalse(TEXT("A dead howitzer lends nobody its range"), Hurt.GetIsSpotInReach(FirstMill, 0));
	Hurt.NoteGunLost(FVelbertGunNumbers::PadsPerPlace);
	TestEqual(TEXT("An unknown one is ignored"), Hurt.GetState().Guns.LostGuns.Num(), FVelbertGunNumbers::PadsPerPlace);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVelbertHoldCheckpointTest, "RTS.Velbert.Rules.HoldCheckpoint", VelbertRulesTestsPrivate::Flags)

bool FVelbertHoldCheckpointTest::RunTest(const FString& Parameters)
{
	using namespace VelbertRulesTestsPrivate;
	FVelbertCheckpoint Checkpoint;
	Checkpoint.Stage = EVelbertStageId::HoldWorkshop;
	Checkpoint.Clock = 900.f;
	Checkpoint.HoldLeft = 200.f;
	const FVelbertState Usual = VelbertCheckpointRules::MakeState(MakeNumbers(), Checkpoint);
	TestTrue(TEXT("Nothing written: all three lies are down, the howitzers live"), Usual.Lies[2].bHasFallen && not Usual.Guns.bIsDestroyed);

	Checkpoint.bAreGunsDestroyed = true;
	Checkpoint.LiesFallen = 1;
	Checkpoint.LostMills = {3};
	Checkpoint.Lie.bIsLit = true;
	Checkpoint.Lie.Dummies = {EVelbertDummy::Standing, EVelbertDummy::Burnt, EVelbertDummy::EmptyPlot, EVelbertDummy::Standing};
	FVelbertRules Rules;
	Rules.Start(MakeNumbers(), VelbertCheckpointRules::MakeState(MakeNumbers(), Checkpoint));
	const FVelbertState& State = Rules.GetState();
	TestTrue(TEXT("The first lie fell"), State.Lies[0].bHasFallen);
	TestFalse(TEXT("The second one did not"), State.Lies[1].bHasFallen);
	TestEqual(TEXT("Its halls are as they were"), State.Lies[1].CountStanding(), 2);
	TestFalse(TEXT("The third one was never touched"), State.Lies[2].bHasFallen || State.Lies[2].bIsLit);
	TestTrue(TEXT("The third mill is lost, not the first"), State.LostMills[2] && not State.LostMills[0]);
	TestTrue(TEXT("The howitzers are dead, at their second place"), State.Guns.bIsDestroyed && State.Guns.Place == 1);
	Rules.Advance(1.f);
	TestFalse(TEXT("Two mills are enough to hold on"), Rules.GetState().GetIsOver());
	TestTrue(TEXT("The clock runs"), Rules.GetState().HoldLeft < 200.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVelbertBreakCauseTest, "RTS.Velbert.Rules.BreakCause", VelbertRulesTestsPrivate::Flags)

bool FVelbertBreakCauseTest::RunTest(const FString& Parameters)
{
	using namespace VelbertRulesTestsPrivate;
	constexpr bool bHasStoodThere = true;
	FVelbertState State;
	State.Column.LastClue = EVelbertClue::Attacked;
	TestEqual(TEXT("Shot at"), UVelbertStage::ChooseBreakFilm(State, bHasStoodThere), FName(TEXT("LieBreaksShot")));
	State.Column.LastClue = EVelbertClue::WorkshopReported;
	TestEqual(TEXT("Light in the valley"), UVelbertStage::ChooseBreakFilm(State, bHasStoodThere), FName(TEXT("LieBreaksLight")));
	State.Column.LastClue = EVelbertClue::UnitSeen;
	TestEqual(TEXT("Soldiers on the road, before it saw the canvas"), UVelbertStage::ChooseBreakFilm(State, not bHasStoodThere), FName(TEXT("LieBreaksSeen")));
	TestEqual(TEXT("At the canvas"), UVelbertStage::ChooseBreakFilm(State, bHasStoodThere), FName(TEXT("LieBreaksClue")));
	State.Guns.bIsDestroyed = true;
	TestEqual(TEXT("Dead howitzers come first"), UVelbertStage::ChooseBreakFilm(State, bHasStoodThere), FName(TEXT("LieBreaksGuns")));

	FVelbertRules Rules = MakeRulesAt(EVelbertStageId::GoHome);
	Rules.Advance(Rules.GetState().Column.WarnLeft + 1.f);
	Rules.NoteColumnAttacked();
	TestTrue(TEXT("The rules keep the cause"), Rules.GetState().bIsLieBroken && Rules.GetState().Column.LastClue == EVelbertClue::Attacked);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVelbertSalvoTest, "RTS.Velbert.Rules.Salvo", VelbertRulesTestsPrivate::Flags)

bool FVelbertSalvoTest::RunTest(const FString& Parameters)
{
	using namespace VelbertRulesTestsPrivate;
	FVelbertRules Rules = MakeRulesAt(EVelbertStageId::Lie1);
	TestEqual(TEXT("A full salvo"), Rules.GetShellsOfNextSalvo(), 6);
	Rules.NoteTruckLost();
	TestEqual(TEXT("One truck less"), Rules.GetShellsOfNextSalvo(), 4);
	Rules.NoteTruckLost();
	Rules.NoteTruckLost();
	TestEqual(TEXT("Never less than two"), Rules.GetShellsOfNextSalvo(), 2);
	Rules.AimNow(EVelbertPlace::Lie1);
	(void)Rules.TakeEvents();
	Rules.Advance(19.f);
	TestEqual(TEXT("Not before 20 s"), Pick(Rules.TakeEvents(), EVelbertEventType::SalvoFired).Num(), 0);
	Rules.Advance(2.f);
	const TArray<FVelbertEvent> Fired = Pick(Rules.TakeEvents(), EVelbertEventType::SalvoFired);
	if (TestEqual(TEXT("One salvo"), Fired.Num(), 1))
	{
		TestEqual(TEXT("With the shells that were left"), Fired[0].Number, 2);
	}
	TestEqual(TEXT("The next one is full again"), Rules.GetShellsOfNextSalvo(), 6);

	Rules.SetConviction(0, 100.f);
	Rules.Advance(0.5f);
	TestTrue(TEXT("The guns drive to lie 2"), Rules.GetState().Guns.bIsMoving && Rules.GetState().Guns.Place == 1);
	Rules.AimNow(EVelbertPlace::Lie2);
	TestEqual(TEXT("Nobody shoots on the road"), Rules.GetState().Guns.Target, EVelbertPlace::None);
	Rules.Advance(Rules.GetNumbers().Guns.LongestMoveSeconds + 1.f);
	TestFalse(TEXT("They are in place at the latest now"), Rules.GetState().Guns.bIsMoving);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVelbertConvictionTest, "RTS.Velbert.Rules.Conviction", VelbertRulesTestsPrivate::Flags)

bool FVelbertConvictionTest::RunTest(const FString& Parameters)
{
	using namespace VelbertRulesTestsPrivate;
	FVelbertRules Rules = MakeRulesAt(EVelbertStageId::Lie1);
	Rules.NoteDummyBurnt(0, 0);
	Rules.NoteDummyBurnt(0, 0);
	TestEqual(TEXT("A dummy burns once"), Rules.GetState().Lies[0].Conviction, 15.f);
	for (int32 Wreck = 0; Wreck < 6; ++Wreck)
	{
		Rules.NoteWreck(0);
	}
	TestEqual(TEXT("Wrecks give 40 at most"), Rules.GetState().Lies[0].Conviction, 55.f);
	FVelbertRing Alone;
	Alone.bHasShield = true;
	Rules.SetRing(0, Alone);
	Rules.Advance(10.f);
	TestNearlyEqual(TEXT("Shield alone: 2 per second"), Rules.GetState().Lies[0].Conviction, 75.f, 0.01f);
	(void)Rules.TakeEvents();
	Rules.Advance(13.f);
	const TArray<FVelbertEvent> Events = Rules.TakeEvents();
	TestEqual(TEXT("Then the lie falls"), Pick(Events, EVelbertEventType::LieFallen).Num(), 1);
	TestEqual(TEXT("And the next stage begins"), Rules.GetState().Stage, EVelbertStageId::Lie2);
	TestEqual(TEXT("Nothing stands there any more"), Rules.GetState().Lies[0].CountStanding(), 0);
	TestEqual(TEXT("An empty plot does not burn"), Rules.GetState().Lies[0].GetDummyState(1), EVelbertDummy::EmptyPlot);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVelbertNeverStillTest, "RTS.Velbert.Rules.NeverStill", VelbertRulesTestsPrivate::Flags)

bool FVelbertNeverStillTest::RunTest(const FString& Parameters)
{
	using namespace VelbertRulesTestsPrivate;
	// Whoever stands in the ring, whatever still stands there: every lie ends by itself.
	constexpr float Longest = 600.f;
	for (const EVelbertStageId Stage : {EVelbertStageId::Lie1, EVelbertStageId::Lie2, EVelbertStageId::Lie3})
	{
		for (int32 Case = 0; Case < 8; ++Case)
		{
			FVelbertRules Rules = MakeRulesAt(Stage);
			const int32 Lie = Rules.GetState().GetActiveLie();
			FVelbertRing Ring;
			Ring.bHasPlayer = (Case & 1) != 0;
			Ring.bHasShield = (Case & 2) != 0;
			Rules.SetRing(Lie, Ring);
			if ((Case & 4) != 0)
			{
				Rules.NoteDummyBurnt(Lie, 0);
				Rules.NoteDummyBurnt(Lie, 3);
			}
			const float Seconds = MeasureFall(Rules, Longest);
			TestTrue(FString::Printf(TEXT("Lie %d, case %d ends (%.0f s)"), Lie + 1, Case, Seconds), Seconds > 0.f);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVelbertColumnTest, "RTS.Velbert.Rules.Column", VelbertRulesTestsPrivate::Flags)

bool FVelbertColumnTest::RunTest(const FString& Parameters)
{
	using namespace VelbertRulesTestsPrivate;
	FVelbertRules Dark = MakeRulesAt(EVelbertStageId::GoHome);
	Dark.OrderBlackout(true);
	Dark.Advance(59.f);
	TestFalse(TEXT("60 s of warning"), Dark.GetState().Column.bIsOnMap);
	Dark.Advance(200.f);
	TestTrue(TEXT("Then it comes"), Dark.GetState().Column.bIsOnMap);
	TestEqual(TEXT("A dark valley gives nothing away"), Dark.GetState().Column.Clues, 0);
	Dark.NoteColumnGone();
	TestTrue(TEXT("Home again: won"), Dark.GetState().bIsWon && not Dark.GetState().bIsLieBroken);

	FVelbertRules Lit = MakeRulesAt(EVelbertStageId::GoHome);
	Lit.Advance(60.f + 65.f);
	TestTrue(TEXT("A lit valley breaks the lie"), Lit.GetState().bIsLieBroken);

	FVelbertRules Seen = MakeRulesAt(EVelbertStageId::GoHome);
	Seen.OrderBlackout(true);
	Seen.SetColumnSees(true);
	Seen.Advance(60.5f + 11.f);
	TestEqual(TEXT("A clue after 10 s in sight"), Seen.GetState().Column.Clues, 1);
	Seen.Advance(20.f);
	TestEqual(TEXT("Then there is time to move the unit away"), Seen.GetState().Column.Clues, 1);
	FVelbertRules MovedAway = Seen;
	MovedAway.SetColumnSees(false);
	MovedAway.Advance(100.f);
	TestEqual(TEXT("Who moves it away gets no second clue"), MovedAway.GetState().Column.Clues, 1);
	Seen.Advance(5.f + 25.f);
	TestTrue(TEXT("Who leaves it there loses the lie"), Seen.GetState().bIsLieBroken);

	FVelbertRules Shot = MakeRulesAt(EVelbertStageId::GoHome);
	Shot.NoteColumnAttacked();
	TestFalse(TEXT("No column, no attack"), Shot.GetState().bIsLieBroken);
	Shot.Advance(61.f);
	Shot.NoteColumnAttacked();
	TestTrue(TEXT("One attack is enough"), Shot.GetState().bIsLieBroken);
	Shot.NoteColumnGone();
	TestFalse(TEXT("Its flight does not win any more"), Shot.GetState().GetIsOver());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVelbertEndTest, "RTS.Velbert.Rules.End", VelbertRulesTestsPrivate::Flags)

bool FVelbertEndTest::RunTest(const FString& Parameters)
{
	using namespace VelbertRulesTestsPrivate;
	UVelbertTuning* const Tuning = NewObject<UVelbertTuning>();
	FVelbertRules Broken = MakeRulesAt(EVelbertStageId::Lie2);
	Broken.NoteGunsDestroyed();
	TestEqual(TEXT("Dead guns break the lie"), Broken.GetState().Stage, EVelbertStageId::HoldWorkshop);
	(void)Broken.TakeEvents();
	Broken.NoteMillLost(0);
	Broken.Advance(359.f);
	TestFalse(TEXT("Six minutes"), Broken.GetState().GetIsOver());
	TestEqual(TEXT("Nobody searches any more"), Pick(Broken.TakeEvents(), EVelbertEventType::FlightStarted).Num(), 0);
	Broken.Advance(2.f);
	TestTrue(TEXT("Then won"), Broken.GetState().bIsWon);
	TestEqual(TEXT("Two mills, no lie"), Tuning->GetPayout(Broken.GetState()), 8);

	FVelbertRules Held = MakeRulesAt(EVelbertStageId::GoHome);
	Held.FinishStage();
	TestEqual(TEXT("Three mills and the lie"), Tuning->GetPayout(Held.GetState()), 16);

	FVelbertRules Mills = MakeRules();
	Mills.NoteMillLost(0);
	Mills.NoteMillLost(0);
	Mills.NoteMillLost(2);
	TestFalse(TEXT("One mill still stands"), Mills.GetState().GetIsOver());
	Mills.NoteMillLost(1);
	TestTrue(TEXT("All mills gone: lost"), Mills.GetState().GetIsOver() && not Mills.GetState().bIsWon);

	FVelbertRules Lost = MakeRules();
	Lost.NoteHqLost();
	Lost.NoteHqLost();
	TestEqual(TEXT("Lost once"), Pick(Lost.TakeEvents(), EVelbertEventType::Lost).Num(), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVelbertAttackTest, "RTS.Velbert.Rules.Attacks", VelbertRulesTestsPrivate::Flags)

bool FVelbertAttackTest::RunTest(const FString& Parameters)
{
	using namespace VelbertRulesTestsPrivate;
	FVelbertRules Rules = MakeRulesAt(EVelbertStageId::Lie3);
	Rules.Advance(111.f);
	const TArray<FVelbertEvent> First = Pick(Rules.TakeEvents(), EVelbertEventType::AttackDeparts);
	if (TestEqual(TEXT("The main attack"), First.Num(), 1))
	{
		TestEqual(TEXT("Goes for the lie of the stage"), First[0].Place, EVelbertPlace::Lie3);
		TestEqual(TEXT("Is the first"), First[0].Number, 1);
	}
	Rules.Advance(211.f);
	TestEqual(TEXT("A second one follows"), Pick(Rules.TakeEvents(), EVelbertEventType::AttackDeparts).Num(), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVelbertFallenLieTest, "RTS.Velbert.Rules.FallenLieIsNoTarget", VelbertRulesTestsPrivate::Flags)

bool FVelbertFallenLieTest::RunTest(const FString& Parameters)
{
	// The howitzers reach the lie before as well (294 m from place 2 to lie 1), but only a lit place that still stands is reported.
	FVelbertRules Rules = VelbertRulesTestsPrivate::MakeRulesAt(EVelbertStageId::Lie2);
	(void)Rules.SwitchLie(0, true);
	(void)Rules.SwitchLie(1, true);
	TestEqual(TEXT("A fallen lie is dark"), Rules.GetGlow(EVelbertPlace::Lie1), 0.f);
	TestTrue(TEXT("The lie of the stage glows"), Rules.GetGlow(EVelbertPlace::Lie2) > 0.f);
	for (int32 Line = 0; Line < Rules.GetNumbers().Flights.Lines.Num(); ++Line)
	{
		TestFalse(TEXT("No plane reports the fallen one"), Rules.PredictReports(Line).Contains(EVelbertPlace::Lie1));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVelbertLaterAttackTest, "RTS.Velbert.Rules.LaterAttack", VelbertRulesTestsPrivate::Flags)

bool FVelbertLaterAttackTest::RunTest(const FString& Parameters)
{
	FVelbertNumbers Numbers;
	constexpr float Later = 15.f;
	Numbers.Attacks.LaterSeconds = {0.f, Later};
	FVelbertCheckpoint Checkpoint;
	Checkpoint.Stage = EVelbertStageId::Lie2;
	FVelbertRules Rules;
	Rules.Start(Numbers, VelbertCheckpointRules::MakeState(Numbers, Checkpoint));
	Rules.Advance(Numbers.Attacks.FirstSeconds + Later - 1.f);
	TestEqual(TEXT("Not at the usual time"), Rules.GetState().AttacksSent, 0);
	Rules.Advance(2.f);
	TestEqual(TEXT("Later by the shorter road"), Rules.GetState().AttacksSent, 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVelbertStepTest, "RTS.Velbert.Rules.SameInAnyStep", VelbertRulesTestsPrivate::Flags)

bool FVelbertStepTest::RunTest(const FString& Parameters)
{
	using namespace VelbertRulesTestsPrivate;
	const auto Play = [](const float StepSeconds)
	{
		FVelbertRules Rules = MakeRulesAt(EVelbertStageId::Lie1);
		(void)Rules.SwitchLie(0, true);
		constexpr float Whole = 1200.f;
		for (int32 Step = 0; Step < FMath::RoundToInt32(Whole / StepSeconds); ++Step)
		{
			Rules.Advance(StepSeconds);
		}
		return Describe(Rules.TakeEvents());
	};
	const FString Fine = Play(0.25f);
	TestTrue(TEXT("Something happened"), Fine.Len() > 100);
	TestEqual(TEXT("A time-lapse gives the same events"), Play(25.f), Fine);
	return true;
}

#endif
