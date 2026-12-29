// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "RTS_Survival/Game/Coop/Paris/Rules/CoopParisRules.h"
#include "RTS_Survival/Game/Net/Lobby/RTSCoopMatchSetup.h"
#include "RTS_Survival/Game/Players/RTSMatchSlots.h"

namespace CoopParisRulesTestsPrivate
{
	constexpr auto Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	const uint8 Tower = CoopParis::Bit(ECoopParisCrown::Tower);
	const uint8 Arc = CoopParis::Bit(ECoopParisCrown::Arc);
	const uint8 Invalides = CoopParis::Bit(ECoopParisCrown::Invalides);

	/** Plays a match in steps of a quarter second and keeps every order with the second in which it came. */
	struct FMatch
	{
		struct FEntry
		{
			double Seconds = 0.0;
			FCoopParisOrder Order;
		};

		FCoopParisRules Rules;
		FCoopParisFacts Facts;
		TArray<FEntry> Log;

		FMatch()
		{
			Facts.bHasArrived = true;
			Run(0.25);
		}

		void Run(const double Seconds)
		{
			constexpr int64 StepMs = 250;
			const int64 End = Facts.Now + static_cast<int64>(Seconds * CoopParis::MsPerSecond);
			while (Facts.Now < End)
			{
				Facts.Now += StepMs;
				TArray<FCoopParisOrder> Orders;
				Rules.Step(Facts, Orders);
				for (const FCoopParisOrder& Order : Orders)
				{
					Log.Add({static_cast<double>(Facts.Now) / CoopParis::MsPerSecond, Order});
				}
			}
		}

		TArray<FEntry> Find(const ECoopParisCommand Command) const
		{
			return Log.FilterByPredicate([Command](const FEntry& Entry) { return Entry.Order.Command == Command; });
		}

		/** Runs until the hold is gone, with three crowns. */
		void Drain()
		{
			Facts.PlayerFlags = CoopParis::AllCrowns;
			for (int32 Second = 0; Second < 1000 && Rules.GetHold() > 0.0; ++Second)
			{
				Run(1.0);
			}
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopParisHoldTest, "RTS.Coop.Paris.Rules.Hold", CoopParisRulesTestsPrivate::Flags)

bool FCoopParisHoldTest::RunTest(const FString& Parameters)
{
	using namespace CoopParisRulesTestsPrivate;
	FMatch Match;
	Match.Facts.PlayerFlags = Tower;
	Match.Run(60.0);
	TestEqual(TEXT("One crown takes nothing"), Match.Rules.GetHold(), 800.0);
	Match.Facts.PlayerFlags = Tower | Arc;
	Match.Run(60.0);
	TestEqual(TEXT("Two crowns take one point per second"), Match.Rules.GetHold(), 740.0, 0.01);
	Match.Facts.PlayerFlags = CoopParis::AllCrowns;
	Match.Run(20.0);
	TestEqual(TEXT("Three crowns take two points per second"), Match.Rules.GetHold(), 700.0, 0.01);
	Match.Facts.Swallowed = Tower;
	Match.Run(20.0);
	TestEqual(TEXT("A swallowed crown does not count"), Match.Rules.GetHold(), 680.0, 0.01);
	TestEqual(TEXT("Counted crowns"), Match.Rules.GetCountedCrowns(), static_cast<uint8>(Arc | Invalides));
	Match.Facts.PlayerFlags = 0;
	Match.Run(120.0);
	TestEqual(TEXT("The hold never comes back"), Match.Rules.GetHold(), 680.0, 0.01);
	Match.Facts.PlayerFlags = CoopParis::AllCrowns;
	Match.Facts.bIsFilmRunning = true;
	Match.Run(30.0);
	TestEqual(TEXT("A film stops the clock of the hold"), Match.Rules.GetHold(), 680.0, 0.01);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopParisNestTest, "RTS.Coop.Paris.Rules.Nests", CoopParisRulesTestsPrivate::Flags)

bool FCoopParisNestTest::RunTest(const FString& Parameters)
{
	using namespace CoopParisRulesTestsPrivate;
	FMatch Match;
	Match.Facts.PlayerFlags = Invalides;
	Match.Run(30.0);
	Match.Facts.PlayerFlags = Invalides | Arc;
	Match.Run(205.0);
	const TArray<FMatch::FEntry> Warnings = Match.Find(ECoopParisCommand::WarnNest);
	if (not TestEqual(TEXT("One warning at 75 percent"), Warnings.Num(), 1))
	{
		return false;
	}
	TestTrue(TEXT("At the crown that was held longest"), Warnings[0].Order.Crown == ECoopParisCrown::Invalides);
	TestEqual(TEXT("The burst waits for the warning"), Match.Find(ECoopParisCommand::BurstNest).Num(), 0);
	Match.Run(30.0);
	const TArray<FMatch::FEntry> Bursts = Match.Find(ECoopParisCommand::BurstNest);
	if (not TestEqual(TEXT("One burst"), Bursts.Num(), 1))
	{
		return false;
	}
	TestEqual(TEXT("Thirty seconds after the warning"), Bursts[0].Seconds - Warnings[0].Seconds, 30.0, 0.3);
	Match.Run(200.0);
	const TArray<FMatch::FEntry> Later = Match.Find(ECoopParisCommand::BurstNest);
	TestEqual(TEXT("The second nest at 50 percent"), Later.Num(), 2);
	TestTrue(TEXT("Never twice at one entrance"), Later.Num() == 2 && Later[1].Order.Crown == ECoopParisCrown::Arc);
	TestEqual(TEXT("The station is lost with the second nest"), Match.Find(ECoopParisCommand::LoseMetro).Num(), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopParisSkippedThresholdTest, "RTS.Coop.Paris.Rules.SkippedThresholds",
                                 CoopParisRulesTestsPrivate::Flags)

bool FCoopParisSkippedThresholdTest::RunTest(const FString& Parameters)
{
	using namespace CoopParisRulesTestsPrivate;
	FMatch Match;
	Match.Facts.PlayerFlags = Tower | Arc;
	// 610 points left: the headquarters takes the hold over both the first and, soon after, the second threshold.
	Match.Run(190.0);
	Match.Facts.bIsSovietHeadquartersGone = true;
	Match.Run(1.0);
	TestEqual(TEXT("The headquarters takes 200 points once"), Match.Rules.GetHold(), 409.0, 0.6);
	Match.Run(130.0);
	const TArray<FMatch::FEntry> Bursts = Match.Find(ECoopParisCommand::BurstNest);
	if (not TestEqual(TEXT("Two nests"), Bursts.Num(), 2))
	{
		return false;
	}
	TestTrue(TEXT("At least a minute apart"), Bursts[1].Seconds - Bursts[0].Seconds >= 60.0 - 0.3);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopParisBreakTest, "RTS.Coop.Paris.Rules.BreakAndVictory",
                                 CoopParisRulesTestsPrivate::Flags)

bool FCoopParisBreakTest::RunTest(const FString& Parameters)
{
	using namespace CoopParisRulesTestsPrivate;
	FMatch Match;
	Match.Facts.PlayerFlags = CoopParis::AllCrowns;
	Match.Run(110.0);
	Match.Facts.bIsSovietHeadquartersGone = true;
	Match.Run(60.0);
	Match.Facts.DeadNests = Tower;
	Match.Drain();
	TestEqual(TEXT("The hold is gone"), Match.Rules.GetHold(), 0.0);
	TestEqual(TEXT("Every nest has burst"), Match.Find(ECoopParisCommand::BurstNest).Num(), 3);
	TestEqual(TEXT("The Soviets break once"), Match.Find(ECoopParisCommand::BreakSoviets).Num(), 1);
	TestTrue(TEXT("A nest killed before is a dead artery"), Match.Rules.GetLivingArteries() == (Arc | Invalides));
	TestEqual(TEXT("The heart waits for its film"), Match.Find(ECoopParisCommand::OpenHeart).Num(), 0);
	Match.Facts.bMayOpenHeart = true;
	Match.Run(1.0);
	TestEqual(TEXT("The heart opens"), Match.Find(ECoopParisCommand::OpenHeart).Num(), 1);
	TestEqual(TEXT("With two arteries"), Match.Find(ECoopParisCommand::OpenArtery).Num(), 2);
	Match.Facts.bIsBreakOver = true;
	Match.Run(1.0);
	TestTrue(TEXT("The last phase"), Match.Rules.GetPhase() == ECoopParisPhase::MotherNest);
	Match.Facts.CutArteries = Arc;
	Match.Run(1.0);
	TestFalse(TEXT("Safe while an artery lives"), Match.Rules.GetIsHeartExposed());
	Match.Facts.DeadNests |= Invalides;
	Match.Run(1.0);
	TestTrue(TEXT("Killing the nest cuts its artery"), Match.Rules.GetIsHeartExposed());
	TestEqual(TEXT("Exposed once"), Match.Find(ECoopParisCommand::ExposeHeart).Num(), 1);
	Match.Facts.bIsHeartDead = true;
	Match.Run(1.0);
	TestTrue(TEXT("Won"), Match.Rules.GetResult() == ECoopParisResult::Victory);
	TestTrue(TEXT("The stage is done"),
	         Match.Rules.GetStage(ECoopParisStage::MotherNest) == ECoopParisStageState::Completed);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopParisHeartFilmTest, "RTS.Coop.Paris.Rules.HeartSafeInItsFilm",
                                 CoopParisRulesTestsPrivate::Flags)

bool FCoopParisHeartFilmTest::RunTest(const FString& Parameters)
{
	using namespace CoopParisRulesTestsPrivate;
	FMatch Match;
	Match.Facts.PlayerFlags = CoopParis::AllCrowns;
	Match.Drain();
	Match.Facts.DeadNests = CoopParis::AllCrowns;
	Match.Facts.bMayOpenHeart = true;
	Match.Run(5.0);
	TestEqual(TEXT("The heart opens"), Match.Find(ECoopParisCommand::OpenHeart).Num(), 1);
	TestTrue(TEXT("No artery is left"), Match.Rules.GetLivingArteries() == 0);
	TestFalse(TEXT("Safe while its film runs"), Match.Rules.GetIsHeartExposed());
	Match.Facts.bIsBreakOver = true;
	Match.Run(1.0);
	TestTrue(TEXT("Exposed after the film"), Match.Rules.GetIsHeartExposed());
	TestEqual(TEXT("Exposed once"), Match.Find(ECoopParisCommand::ExposeHeart).Num(), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopParisDefeatTest, "RTS.Coop.Paris.Rules.DefeatAndMetro",
                                 CoopParisRulesTestsPrivate::Flags)

bool FCoopParisDefeatTest::RunTest(const FString& Parameters)
{
	using namespace CoopParisRulesTestsPrivate;
	FMatch Match;
	TestTrue(TEXT("The station waits"), Match.Rules.GetStage(ECoopParisStage::LastMetro) == ECoopParisStageState::Active);
	Match.Facts.bIsMetroFreed = true;
	Match.Drain();
	TestEqual(TEXT("A freed station cannot be lost"), Match.Find(ECoopParisCommand::LoseMetro).Num(), 0);
	TestTrue(TEXT("Freed"), Match.Rules.GetStage(ECoopParisStage::LastMetro) == ECoopParisStageState::Completed);
	Match.Facts.LivingHeadquarters = CoopParis::PlayerBit(1);
	Match.Run(1.0);
	FMatch Close;
	Close.Drain();
	const TArray<FMatch::FEntry> Lost = Close.Find(ECoopParisCommand::LoseMetro);
	if (not TestEqual(TEXT("Nobody came for the station"), Lost.Num(), 1))
	{
		return false;
	}
	FMatch LastMoment;
	LastMoment.Facts.PlayerFlags = CoopParis::AllCrowns;
	LastMoment.Run(Lost[0].Seconds - 0.25 - static_cast<double>(LastMoment.Facts.Now) / CoopParis::MsPerSecond);
	TestTrue(TEXT("Still waiting"),
	         LastMoment.Rules.GetStage(ECoopParisStage::LastMetro) == ECoopParisStageState::Active);
	LastMoment.Facts.bIsMetroFreed = true;
	LastMoment.Run(0.25);
	TestTrue(TEXT("Out in the step of the burst is out"),
	         LastMoment.Rules.GetStage(ECoopParisStage::LastMetro) == ECoopParisStageState::Completed);
	TestTrue(TEXT("Either headquarters loses the match"), Match.Rules.GetResult() == ECoopParisResult::Defeat);
	TestEqual(TEXT("The guest's one"), Match.Rules.GetLostHeadquarters(), static_cast<uint8>(2));
	const int32 Orders = Match.Log.Num();
	Match.Run(60.0);
	TestEqual(TEXT("Nothing happens after the end"), Match.Log.Num(), Orders);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopParisOldNestTest, "RTS.Coop.Paris.Rules.OldNest", CoopParisRulesTestsPrivate::Flags)

bool FCoopParisOldNestTest::RunTest(const FString& Parameters)
{
	using namespace CoopParisRulesTestsPrivate;
	for (const bool bIsOn : {false, true})
	{
		FCoopParisTuning Tuning;
		Tuning.bDrainsBesideOldNest = bIsOn;
		FMatch Match;
		Match.Rules = FCoopParisRules(Tuning);
		Match.Run(0.25);
		Match.Facts.PlayerFlags = Arc | Invalides;
		// Down to 75 percent, and through the warning.
		Match.Run(231.0);
		const FCoopParisNest& Nest = Match.Rules.GetNest(0);
		TestEqual(TEXT("The first nest is open"), Nest.Phase, ECoopParisNestPhase::Alive);
		Match.Facts.Swallowed = CoopParis::Bit(Nest.Crown);
		Match.Run(200.0);
		TestEqual(TEXT("One crown is not enough"), Match.Rules.GetLoss(), 0.0);
		Match.Run(60.0);
		TestEqual(TEXT("The way out opens only when it is on"), Match.Rules.GetLoss(), bIsOn ? 0.5 : 0.0);
		Match.Facts.PlayerFlags = Arc | Invalides | Tower;
		Match.Run(1.0);
		TestEqual(TEXT("Two free crowns count in full"), Match.Rules.GetLoss(), 1.0);
		Match.Facts.PlayerFlags = CoopParis::Bit(Nest.Crown);
		Match.Run(1.0);
		TestEqual(TEXT("The overgrown crown alone is not enough"), Match.Rules.GetLoss(), 0.0);
		Match.Facts.PlayerFlags = Arc | Invalides;
		Match.Facts.DeadNests = CoopParis::Bit(Nest.Crown);
		Match.Run(1.0);
		TestEqual(TEXT("A dead nest frees nothing before its growth is gone"), Match.Rules.GetLoss(), 0.0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopParisSeatsTest, "RTS.Coop.Paris.Rules.GrowthSeat", CoopParisRulesTestsPrivate::Flags)

bool FCoopParisSeatsTest::RunTest(const FString& Parameters)
{
	constexpr int32 Growth = RTSPlayers::MaxPlayers;
	FRTSCoopMatchSetup Setup;
	TestFalse(TEXT("Berlin has three seats"), Setup.Shared.Sides().GetPlays(Growth));
	Setup.Shared.Map = ERTSCoopMap::Custom;
	TestFalse(TEXT("So has a co-op map of a player"), Setup.Shared.Sides().GetPlays(Growth));
	Setup.Shared.Map = ERTSCoopMap::Paris;
	const FRTSMatchSides Sides = Setup.Shared.Sides();
	TestTrue(TEXT("The players are allies"), Sides.GetAreAllied(FRTSMatchSlots::Host, FRTSMatchSlots::Guest));
	for (const int32 Player : {1, 2, 3})
	{
		TestTrue(TEXT("The growth has a seat"), Sides.GetPlays(Growth));
		TestFalse(TEXT("It is nobody's ally"), Sides.GetAreAllied(Growth, Player));
	}
	FRTSMatchSlots Slots;
	constexpr uint32 Revision = 1;
	constexpr uint8 Camo = 0;
	const FRTSSeatChoice First{FRTSMatchSlots::Host, ERTSFaction::GerBreakthroughDoctrine, 1, FRTSMatchSlots::Host};
	const FRTSSeatChoice Second{FRTSMatchSlots::Guest, ERTSFaction::GerStrikeDivision, 2, FRTSMatchSlots::Guest};
	// Both AI seats may be camo: the growth shows no team colour.
	TestTrue(TEXT("The lobby choices make a match"), Slots.ConfigureRows(Revision, First, Second, Camo,
	         FRTSMatchSlots::Host, Sides, Setup.Shared.AIPalette(Growth)));
	TestTrue(TEXT("With a row for the growth"), Slots.Find(Growth) != nullptr);
	TestFalse(TEXT("The players do not fight each other"), Slots.HumansAreRivals());
	return true;
}
#endif
