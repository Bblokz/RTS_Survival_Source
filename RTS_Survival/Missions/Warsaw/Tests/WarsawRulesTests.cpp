// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Missions/Warsaw/Rules/WarsawRules.h"

#include "Misc/AutomationTest.h"
#include "RTS_Survival/Missions/Warsaw/Checkpoints/WarsawCheckpointRules.h"
#include "RTS_Survival/Missions/Warsaw/Data/WarsawData.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace WarsawRulesTestsPrivate
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	/** The rows the layout import writes, with rough places: only the distances between them matter here. */
	FWarsawNumbers MakeNumbers()
	{
		FWarsawNumbers Numbers;
		const auto Add = [&Numbers](const EWarsawRaidTarget Target, const int32 Weight, const double X, const double Y)
		{
			FWarsawRaidRow& Row = Numbers.Raids.AddDefaulted_GetRef();
			Row.Target = Target;
			Row.Weight = Weight;
			Row.Place = FVector2D(X, Y);
		};
		Add(EWarsawRaidTarget::IslandNorth, 1, 8500.0, 2263.0);
		Add(EWarsawRaidTarget::IslandSouth, 1, -16500.0, 6966.0);
		Add(EWarsawRaidTarget::Power, 2, -10800.0, -500.0);
		Add(EWarsawRaidTarget::Brewery, 3, -13500.0, -27500.0);
		Add(EWarsawRaidTarget::OldTown, 1, 7300.0, -12600.0);
		return Numbers;
	}

	FWarsawRules MakeRules(const int32 Seed = 7)
	{
		FWarsawRules Rules;
		const FWarsawNumbers Numbers = MakeNumbers();
		Rules.Start(Numbers, WarsawCheckpointRules::MakeFreshState(Numbers, Seed));
		return Rules;
	}

	TArray<FWarsawEvent> Pick(const TArray<FWarsawEvent>& Events, const EWarsawEventType Type)
	{
		return Events.FilterByPredicate([Type](const FWarsawEvent& Event) { return Event.Type == Type; });
	}

	FString Describe(const TArray<FWarsawEvent>& Events)
	{
		FString Text;
		for (const FWarsawEvent& Event : Events)
		{
			Text += FString::Printf(TEXT("%d/%d/%d/%d/%d;"), static_cast<int32>(Event.Type), static_cast<int32>(Event.Pocket),
			                        static_cast<int32>(Event.Road), static_cast<int32>(Event.Raid), Event.Number);
		}
		return Text;
	}

	void HoldLanding(FWarsawRules& Rules)
	{
		Rules.NoteHqDeployed();
		Rules.NoteGrainTruckCaptured();
		Rules.Advance(1.f);
		Rules.NoteLandingHeld(EWarsawRaidTarget::IslandNorth);
		Rules.Advance(1.f);
	}

	void Feed(FWarsawRules& Rules, const EWarsawPocket Pocket, const int32 Trucks)
	{
		for (int32 Truck = 0; Truck < Trucks; ++Truck)
		{
			(void)Rules.NoteTruckDelivered(Pocket);
		}
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWarsawFoodTest, "RTS.Warsaw.Rules.Food", WarsawRulesTestsPrivate::Flags)

bool FWarsawFoodTest::RunTest(const FString& Parameters)
{
	using namespace WarsawRulesTestsPrivate;
	FWarsawRules Rules = MakeRules();
	Rules.Advance(200.f);
	TestEqual(TEXT("No hunger before a landing"), Rules.GetState().GetPocket(EWarsawPocket::Power).Food, 0.75f);
	HoldLanding(Rules);
	(void)Rules.TakeEvents();
	Rules.Advance(225.f);
	TestNearlyEqual(TEXT("Half a store in half of 450 s"), Rules.GetState().GetPocket(EWarsawPocket::Power).Food, 0.25f, 0.01f);
	TestEqual(TEXT("Every pocket warns once"), Pick(Rules.TakeEvents(), EWarsawEventType::PocketStarving).Num(), 3);
	Feed(Rules, EWarsawPocket::Brewery, 3);
	TestTrue(TEXT("Three trucks join"), Rules.GetState().GetPocket(EWarsawPocket::Brewery).GetHasJoined());
	const float Before = Rules.GetState().GetPocket(EWarsawPocket::Power).Food;
	Feed(Rules, EWarsawPocket::Power, 1);
	TestNearlyEqual(TEXT("Brewery bread feeds more"), Rules.GetState().GetPocket(EWarsawPocket::Power).Food - Before, 0.25f, 0.001f);
	Rules.Advance(125.f);
	TestFalse(TEXT("The Old Town starved"), Rules.GetState().GetPocket(EWarsawPocket::OldTown).GetIsAlive());
	TestFalse(TEXT("Grain for the dead is lost"), Rules.NoteTruckDelivered(EWarsawPocket::OldTown));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWarsawConvoyTest, "RTS.Warsaw.Rules.Convoys", WarsawRulesTestsPrivate::Flags)

bool FWarsawConvoyTest::RunTest(const FString& Parameters)
{
	using namespace WarsawRulesTestsPrivate;
	int32 SameAsThrough = 0;
	int32 Free = 0;
	for (int32 Seed = 1; Seed <= 300; ++Seed)
	{
		FWarsawRules Rules = MakeRules(Seed);
		// First, because the road of convoy one is chosen the moment the landing is held.
		Rules.NoteConvoyThrough(EWarsawRoad::River);
		HoldLanding(Rules);
		// The food would run out and that does not matter here.
		Rules.Advance(1300.f);
		const TArray<EWarsawRoad> Roads = Rules.GetState().Roads;
		if (not TestEqual(TEXT("Ten convoys"), Roads.Num(), 10))
		{
			return false;
		}
		for (int32 Index = 2; Index < Roads.Num(); ++Index)
		{
			TestFalse(TEXT("Never three times the same road"),
			          Roads[Index] == Roads[Index - 1] && Roads[Index] == Roads[Index - 2]);
		}
		SameAsThrough += Roads[0] == EWarsawRoad::River ? 1 : 0;
		++Free;
	}
	TestNearlyEqual(TEXT("Two to one for the road that worked"), static_cast<float>(SameAsThrough) / Free, 0.667f, 0.08f);

	FWarsawRules Rules = MakeRules();
	HoldLanding(Rules);
	const float Left = Rules.GetSecondsToConvoy();
	TestTrue(TEXT("The first road is known a minute ahead"), Left > 55.f && Left <= 60.f && Rules.GetState().NextRoad != EWarsawRoad::None);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWarsawRaidTest, "RTS.Warsaw.Rules.Raids", WarsawRulesTestsPrivate::Flags)

bool FWarsawRaidTest::RunTest(const FString& Parameters)
{
	using namespace WarsawRulesTestsPrivate;
	const FWarsawNumbers Numbers = MakeNumbers();
	for (int32 Seed = 1; Seed <= 50; ++Seed)
	{
		FWarsawRules Rules = MakeRules(Seed);
		HoldLanding(Rules);
		(void)Rules.TakeEvents();
		Rules.Advance(95.f);
		const TArray<FWarsawEvent> First = Pick(Rules.TakeEvents(), EWarsawEventType::RaidDeparts);
		TestTrue(TEXT("The first raid goes for the landing"), First.Num() == 1 && First[0].Raid == EWarsawRaidTarget::IslandNorth);
		Rules.SetFood(EWarsawPocket::Brewery, 1.f);
		Rules.SetFood(EWarsawPocket::Power, 1.f);
		Rules.SetFood(EWarsawPocket::OldTown, 1.f);
		Rules.Advance(160.f);
		const TArray<FWarsawEvent> Pair = Pick(Rules.TakeEvents(), EWarsawEventType::RaidDeparts);
		if (not TestEqual(TEXT("Raids come in pairs"), Pair.Num(), 2))
		{
			continue;
		}
		const auto GetPlace = [&Numbers](const EWarsawRaidTarget Target)
		{
			return Numbers.Raids.FindByPredicate([Target](const FWarsawRaidRow& Row) { return Row.Target == Target; })->Place;
		};
		TestTrue(TEXT("Far apart"), FVector2D::Distance(GetPlace(Pair[0].Raid), GetPlace(Pair[1].Raid)) >= Numbers.RaidPairApartCm);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWarsawVaultTest, "RTS.Warsaw.Rules.Vault", WarsawRulesTestsPrivate::Flags)

bool FWarsawVaultTest::RunTest(const FString& Parameters)
{
	using namespace WarsawRulesTestsPrivate;
	const float Shares[] = {0.17f, 0.58f, 0.72f, 0.79f};
	constexpr EWarsawPocket Pockets[] = {EWarsawPocket::Brewery, EWarsawPocket::Power, EWarsawPocket::OldTown};
	for (int32 Friends = 0; Friends < 4; ++Friends)
	{
		FWarsawRules Rules = MakeRules();
		HoldLanding(Rules);
		for (int32 Index = 0; Index < Friends; ++Index)
		{
			Feed(Rules, Pockets[Index], 3);
		}
		constexpr bool bIsBySecondWay = false;
		Rules.NoteBreach(bIsBySecondWay);
		TestEqual(TEXT("120 s and 120 s per friend"), Rules.GetState().VaultTotal, 120.f + 120.f * Friends);
		TestEqual(TEXT("The first silo burns"), Rules.GetState().GetSiloState(0), 1);
		Rules.Advance(100.f);
		Rules.NoteVaultReached();
		TestTrue(TEXT("Won"), Rules.GetState().bIsWon);
		TestNearlyEqual(TEXT("Seed share after 100 s"), Rules.GetState().GetSeedShare(), Shares[Friends], 0.01f);
	}
	FWarsawRules Rules = MakeRules();
	HoldLanding(Rules);
	constexpr bool bIsBySecondWay = true;
	Rules.NoteBreach(bIsBySecondWay);
	(void)Rules.TakeEvents();
	Rules.Advance(60.f);
	const TArray<FWarsawEvent> Events = Rules.TakeEvents();
	TestEqual(TEXT("The gate garrison comes to the court"), Pick(Events, EWarsawEventType::GateGarrisonToCourt).Num(), 1);
	TestEqual(TEXT("No convoy after the breach"), Rules.GetSecondsToConvoy() < 0.f, true);
	Rules.Advance(61.f);
	const TArray<FWarsawEvent> End = Rules.TakeEvents();
	TestEqual(TEXT("Lost with the vault"), Pick(End, EWarsawEventType::Lost).Num(), 1);
	TestEqual(TEXT("All four silos burnt"), Pick(Events, EWarsawEventType::SiloBurnt).Num() + Pick(End, EWarsawEventType::SiloBurnt).Num(), 4);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWarsawLateDivisionTest, "RTS.Warsaw.Rules.LateDivision", WarsawRulesTestsPrivate::Flags)

bool FWarsawLateDivisionTest::RunTest(const FString& Parameters)
{
	using namespace WarsawRulesTestsPrivate;
	FWarsawRules Rules = MakeRules();
	HoldLanding(Rules);
	Rules.NoteNearCitadel();
	TestTrue(TEXT("A scout alone does not call it"), Rules.GetSecondsToLateDivision() < 0.f);
	Rules.NoteGateGarrisonDead();
	TestNearlyEqual(TEXT("One minute"), Rules.GetSecondsToLateDivision(), 60.f, 0.5f);
	Rules.Advance(30.f);
	Rules.NoteSiteDone(EWarsawSite::RailJunction);
	TestNearlyEqual(TEXT("The junction still helps"), Rules.GetSecondsToLateDivision(), 120.f, 0.5f);
	(void)Rules.TakeEvents();
	Rules.Advance(121.f);
	TestEqual(TEXT("It enters once"), Pick(Rules.TakeEvents(), EWarsawEventType::LateDivisionEnters).Num(), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWarsawTimeLapseTest, "RTS.Warsaw.Rules.TimeLapse", WarsawRulesTestsPrivate::Flags)

bool FWarsawTimeLapseTest::RunTest(const FString& Parameters)
{
	using namespace WarsawRulesTestsPrivate;
	FWarsawRules Slow = MakeRules();
	FWarsawRules Fast = MakeRules();
	HoldLanding(Slow);
	HoldLanding(Fast);
	for (int32 Step = 0; Step < 12000; ++Step)
	{
		Slow.Advance(0.1f);
	}
	Fast.Advance(1200.f);
	TestEqual(TEXT("The same events in the same order"), Describe(Slow.TakeEvents()), Describe(Fast.TakeEvents()));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWarsawCheckpointTest, "RTS.Warsaw.Rules.Checkpoint", WarsawRulesTestsPrivate::Flags)

bool FWarsawCheckpointTest::RunTest(const FString& Parameters)
{
	using namespace WarsawRulesTestsPrivate;
	// Play to minute 20 and describe it as a checkpoint: both must know the same.
	FWarsawRules Played = MakeRules();
	Played.NoteHqDeployed();
	Played.NoteGrainTruckCaptured();
	Played.Advance(480.f);
	Played.NoteLandingHeld(EWarsawRaidTarget::IslandNorth);
	Played.Advance(100.f);
	Feed(Played, EWarsawPocket::OldTown, 3);
	Played.Advance(620.f);

	FWarsawCheckpoint Checkpoint;
	Checkpoint.Name = TEXT("Test");
	Checkpoint.Stage = EWarsawStageId::Pockets;
	Checkpoint.Clock = 1200.f;
	Checkpoint.LandingHeldAt = 480.f;
	Checkpoint.Pockets = Played.GetState().Pockets;
	Checkpoint.DugSeconds = Played.GetState().DugSeconds;
	const FWarsawState Jumped = WarsawCheckpointRules::MakeState(MakeNumbers(), Checkpoint, 7);
	const FWarsawState& State = Played.GetState();
	TestEqual(TEXT("Stage"), Jumped.Stage, State.Stage);
	TestNearlyEqual(TEXT("Hunger clock"), Jumped.HungerClock, State.HungerClock, 0.5f);
	TestEqual(TEXT("Convoys"), Jumped.ConvoysSent, State.ConvoysSent);
	TestEqual(TEXT("Raid pairs"), Jumped.RaidPairsSent, State.RaidPairsSent);
	TestEqual(TEXT("Landing raid"), Jumped.bIsLandingRaidSent, State.bIsLandingRaidSent);
	TestEqual(TEXT("Praga probe"), Jumped.bIsPragaProbeSent, State.bIsPragaProbeSent);
	TestEqual(TEXT("Second way"), Jumped.bIsSecondWayOpen, State.bIsSecondWayOpen);
	TestEqual(TEXT("Roads"), Jumped.Roads.Num(), State.Roads.Num());

	FWarsawRules FromJump;
	FromJump.Start(MakeNumbers(), Jumped);
	TestNearlyEqual(TEXT("Next convoy"), FromJump.GetSecondsToConvoy(), Played.GetSecondsToConvoy(), 0.5f);
	TestEqual(TEXT("A jump tells nothing"), FromJump.TakeEvents().Num(), 0);

	Checkpoint.bIsBreached = true;
	Checkpoint.Stage = EWarsawStageId::Citadel;
	Checkpoint.BurnedSeconds = 70.f;
	const FWarsawState Burning = WarsawCheckpointRules::MakeState(MakeNumbers(), Checkpoint, 7);
	TestEqual(TEXT("The vault keeps burning"), Burning.VaultLeft, Burning.VaultTotal - 70.f);
	TestTrue(TEXT("No division while the garrisons live"), Burning.LateDivisionCalledAt < 0.f);

	Checkpoint.DeadGarrisons.Add(TEXT("g_gate"));
	const FWarsawState Called = WarsawCheckpointRules::MakeState(MakeNumbers(), Checkpoint, 7);
	TestTrue(TEXT("The division came while the vault burned"), Called.bIsLateDivisionIn);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWarsawMissingConvoyTest, "RTS.Warsaw.Rules.MissingConvoy", WarsawRulesTestsPrivate::Flags)

bool FWarsawMissingConvoyTest::RunTest(const FString& Parameters)
{
	using namespace WarsawRulesTestsPrivate;
	FWarsawRules Rules = MakeRules();
	HoldLanding(Rules);
	Rules.Advance(Rules.GetSecondsToConvoy() + 1.f);
	TestEqual(TEXT("First convoy left"), Rules.GetState().ConvoysSent, 1);
	const EWarsawRoad First = Rules.GetState().Roads.Last();
	TestTrue(TEXT("It gets a second try"), Rules.NoteConvoyMissing(1));
	TestEqual(TEXT("It does not count"), Rules.GetState().ConvoysSent, 0);
	Rules.Advance(1.f);
	TestEqual(TEXT("It comes again"), Rules.GetState().ConvoysSent, 1);
	TestTrue(TEXT("On the other road"), Rules.GetState().Roads.Num() == 1 && Rules.GetState().Roads.Last() != First);
	TestFalse(TEXT("Only one second try"), Rules.NoteConvoyMissing(1));
	Rules.SendConvoyNow();
	TestFalse(TEXT("A convoy of the console stays lost"), Rules.NoteConvoyMissing(2));
	return true;
}

#endif
