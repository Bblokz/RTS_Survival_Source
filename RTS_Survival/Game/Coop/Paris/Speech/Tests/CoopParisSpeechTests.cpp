// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Game/Coop/Paris/Speech/CoopParisSpeech.h"

#include "RTS_Survival/Game/Coop/Paris/CoopParisEngine.h"

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "RTS_Survival/Game/Coop/Paris/Speech/CoopParisBridgeWatch.h"

#if WITH_DEV_AUTOMATION_TESTS

// The expected numbers are the Id column of Docs/Campaign/ParisCoopVoiceLines.md, not read back from the code.
namespace CoopParisSpeechTests
{
	constexpr auto Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	/** A match that a test changes and lets the host look at. */
	struct FMatch
	{
		FCoopParisSnapshot Snapshot;
		FCoopParisSpeechFacts Facts;
		FCoopParisSpeech Speech;
		TArray<FCoopParisSpokenCue> Last;

		FMatch()
		{
			Snapshot.Phase = ECoopParisPhase::Crowns;
			Snapshot.SovietFlags = CoopParis::AllCrowns;
			Facts.Now = 1000;
			StepAfter(0);
		}

		TArray<uint16> StepAfter(const int64 Seconds)
		{
			Facts.Now += Seconds * CoopParis::MsPerSecond;
			Facts.Snapshot = &Snapshot;
			Last.Reset();
			Speech.Step(Facts, Last);
			TArray<uint16> Cues;
			for (const FCoopParisSpokenCue& Cue : Last)
			{
				Cues.Add(Cue.Cue);
			}
			return Cues;
		}

		void Give(const ECoopParisCrown Crown, const bool bToPlayers)
		{
			const uint8 Bit = CoopParis::Bit(Crown);
			Snapshot.PlayerFlags = bToPlayers ? Snapshot.PlayerFlags | Bit : Snapshot.PlayerFlags & ~Bit;
			Snapshot.SovietFlags = bToPlayers ? Snapshot.SovietFlags & ~Bit : Snapshot.SovietFlags | Bit;
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopParisCueTableTest, "RTS.Coop.Paris.Speech.CueTable", CoopParisSpeechTests::Flags)
bool FCoopParisCueTableTest::RunTest(const FString&)
{
	int32 Expected = 1;
	for (const FCoopParisLineGroup& Group : CoopParisCues::GetGroups())
	{
		TestEqual(TEXT("Groups follow each other without a gap"), static_cast<int32>(Group.First), Expected);
		TestTrue(TEXT("Priority is 1 to 4"), Group.Priority >= 1 && Group.Priority <= 4);
		Expected += Group.Variants;
	}
	TestEqual(TEXT("The last line of the match is 108"), Expected, 109);
	using CoopParisCues::AtCrown;
	TestEqual(TEXT("Taken Arc"), static_cast<int32>(AtCrown(ECoopParisLine::Taken, ECoopParisCrown::Arc)), 2);
	TestEqual(TEXT("Taken Invalides"), static_cast<int32>(AtCrown(ECoopParisLine::Taken, ECoopParisCrown::Invalides)), 4);
	TestEqual(TEXT("Taken Tower"), static_cast<int32>(AtCrown(ECoopParisLine::Taken, ECoopParisCrown::Tower)), 6);
	TestEqual(TEXT("Gift Tower"), static_cast<int32>(AtCrown(ECoopParisLine::Gift, ECoopParisCrown::Tower)), 26);
	TestEqual(TEXT("Gift Invalides"), static_cast<int32>(AtCrown(ECoopParisLine::Gift, ECoopParisCrown::Invalides)), 28);
	TestEqual(TEXT("Artery Arc"), static_cast<int32>(AtCrown(ECoopParisLine::ArteryCut, ECoopParisCrown::Arc)), 98);
	TestEqual(TEXT("Artery Tower"), static_cast<int32>(AtCrown(ECoopParisLine::ArteryCut, ECoopParisCrown::Tower)), 100);
	TestEqual(TEXT("The title of the opening has no words"), static_cast<int32>(CoopParisCues::FindFilmCue(ECoopParisFilm::Opening, 0)), 0);
	TestEqual(TEXT("Second shot of the opening"), static_cast<int32>(CoopParisCues::FindFilmCue(ECoopParisFilm::Opening, 1)), 109);
	TestEqual(TEXT("Seventh shot of the opening"), static_cast<int32>(CoopParisCues::FindFilmCue(ECoopParisFilm::Opening, 6)), 114);
	TestEqual(TEXT("The return has no words"), static_cast<int32>(CoopParisCues::FindFilmCue(ECoopParisFilm::Opening, 7)), 0);
	TestEqual(TEXT("North defeat"), static_cast<int32>(CoopParisCues::FindFilmCue(ECoopParisFilm::DefeatNorth, 0)), 123);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopParisSpeechCrownsTest, "RTS.Coop.Paris.Speech.Crowns", CoopParisSpeechTests::Flags)
bool FCoopParisSpeechCrownsTest::RunTest(const FString&)
{
	CoopParisSpeechTests::FMatch Match;
	TestTrue(TEXT("The first look is silent"), Match.StepAfter(1).IsEmpty());
	Match.Give(ECoopParisCrown::Arc, true);
	TestTrue(TEXT("Taking the Arc"), Match.StepAfter(1) == TArray<uint16>{2});
	TestTrue(TEXT("Its gift later"), Match.StepAfter(12) == TArray<uint16>{27});
	Match.Give(ECoopParisCrown::Tower, true);
	TestTrue(TEXT("The second crown"), Match.StepAfter(1) == TArray<uint16>{6, 31});
	Match.Give(ECoopParisCrown::Arc, false);
	TestTrue(TEXT("Losing the Arc"), Match.StepAfter(20).Contains(8));
	Match.Give(ECoopParisCrown::Arc, true);
	TestTrue(TEXT("The other text the second time"), Match.StepAfter(30).Contains(3));
	Match.Give(ECoopParisCrown::Arc, false);
	Match.StepAfter(31);
	Match.Give(ECoopParisCrown::Arc, true);
	TestTrue(TEXT("The first text again"), Match.StepAfter(1).Contains(2));
	Match.Give(ECoopParisCrown::Arc, false);
	Match.StepAfter(1);
	Match.Give(ECoopParisCrown::Arc, true);
	const TArray<uint16> Early = Match.StepAfter(1);
	TestFalse(TEXT("Silent within 30 s"), Early.Contains(2) || Early.Contains(3));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopParisSpeechContestedTest, "RTS.Coop.Paris.Speech.Contested", CoopParisSpeechTests::Flags)
bool FCoopParisSpeechContestedTest::RunTest(const FString&)
{
	CoopParisSpeechTests::FMatch Match;
	Match.Give(ECoopParisCrown::Tower, true);
	Match.StepAfter(1);
	Match.Snapshot.AttackedCrowns = CoopParis::Bit(ECoopParisCrown::Tower);
	TestFalse(TEXT("Not at once"), Match.StepAfter(1).Contains(18));
	TestTrue(TEXT("After two seconds"), Match.StepAfter(2).Contains(18));
	TestFalse(TEXT("Then a pause"), Match.StepAfter(60).Contains(19));
	TestTrue(TEXT("The other text after 75 s"), Match.StepAfter(15).Contains(19));
	CoopParisSpeechTests::FMatch Soviet;
	Soviet.Snapshot.AttackedCrowns = CoopParis::Bit(ECoopParisCrown::Tower);
	Soviet.StepAfter(1);
	TestTrue(TEXT("Nothing for a Soviet crown"), Soviet.StepAfter(5).IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopParisSpeechSwallowedTest, "RTS.Coop.Paris.Speech.Swallowed", CoopParisSpeechTests::Flags)
bool FCoopParisSpeechSwallowedTest::RunTest(const FString&)
{
	CoopParisSpeechTests::FMatch Match;
	const uint8 Arc = CoopParis::Bit(ECoopParisCrown::Arc);
	Match.Snapshot.Swallowed = Arc;
	TestTrue(TEXT("A Soviet crown"), Match.StepAfter(1) == TArray<uint16>{20});
	Match.Snapshot.Swallowed = 0;
	Match.StepAfter(1);
	Match.Snapshot.Swallowed = Arc;
	TestTrue(TEXT("The text about getting it back needs a player crown"), Match.StepAfter(90) == TArray<uint16>{20});
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopParisSpeechHoldTest, "RTS.Coop.Paris.Speech.HoldAndNests", CoopParisSpeechTests::Flags)
bool FCoopParisSpeechHoldTest::RunTest(const FString&)
{
	CoopParisSpeechTests::FMatch Match;
	Match.Snapshot.Hold = 0.75f;
	Match.Snapshot.Nests[0] = {ECoopParisNestPhase::Warned, ECoopParisCrown::Arc, 0, 100};
	TestTrue(TEXT("The hold speaks first"), Match.StepAfter(1) == TArray<uint16>{36});
	TestTrue(TEXT("The nest waits for it"), Match.StepAfter(5).IsEmpty());
	TestTrue(TEXT("Then the warning"), Match.StepAfter(1) == TArray<uint16>{39});
	Match.Snapshot.Nests[0].Phase = ECoopParisNestPhase::Alive;
	TestTrue(TEXT("The film tells about the first nest"), Match.StepAfter(30).IsEmpty());
	Match.Snapshot.Hold = 0.2f;
	TestTrue(TEXT("Only the lowest threshold"), Match.StepAfter(1) == TArray<uint16>{38});
	Match.Snapshot.Nests[1] = {ECoopParisNestPhase::Warned, ECoopParisCrown::Tower, 0, 100};
	TestTrue(TEXT("Second warning and the last call of the station"), Match.StepAfter(6) == TArray<uint16>{43, 90});
	Match.Snapshot.Nests[1].Phase = ECoopParisNestPhase::Alive;
	Match.Snapshot.Metro = ECoopParisMetroState::Lost;
	TestTrue(TEXT("Second nest and the lost station"), Match.StepAfter(30) == TArray<uint16>{49, 91});
	Match.Snapshot.Nests[0].Phase = ECoopParisNestPhase::Dead;
	TestTrue(TEXT("Nest dead"), Match.StepAfter(1) == TArray<uint16>{64});
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopParisSpeechFilmTest, "RTS.Coop.Paris.Speech.Films", CoopParisSpeechTests::Flags)
bool FCoopParisSpeechFilmTest::RunTest(const FString&)
{
	CoopParisSpeechTests::FMatch Match;
	Match.Facts.bIsFilmRunning = true;
	Match.Give(ECoopParisCrown::Arc, true);
	TestTrue(TEXT("Silent during a film"), Match.StepAfter(5).IsEmpty());
	Match.Facts.bIsFilmRunning = false;
	Match.Facts.OpeningOverAt = Match.Facts.Now;
	TestTrue(TEXT("What happened is told afterwards"), Match.StepAfter(1) == TArray<uint16>{2});
	TestTrue(TEXT("Orders two seconds after the opening"), Match.StepAfter(1) == TArray<uint16>{1});
	Match.Snapshot.Result = ECoopParisResult::Defeat;
	Match.Give(ECoopParisCrown::Tower, true);
	TestTrue(TEXT("Silent once the match is over"), Match.StepAfter(60).IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopParisSpeechHelpTest, "RTS.Coop.Paris.Speech.Help", CoopParisSpeechTests::Flags)
bool FCoopParisSpeechHelpTest::RunTest(const FString&)
{
	CoopParisSpeechTests::FMatch Match;
	Match.Snapshot.AttackedHeadquarters = CoopParis::PlayerBit(1);
	TestTrue(TEXT("South calls"), Match.StepAfter(1) == TArray<uint16>{71});
	TestEqual(TEXT("Only the north player hears it"), static_cast<int32>(Match.Last[0].Audience), 2);
	TestTrue(TEXT("Not again within 90 s"), Match.StepAfter(60).IsEmpty());
	TestTrue(TEXT("Then the other text"), Match.StepAfter(30) == TArray<uint16>{72});
	Match.Snapshot.HeadquartersPercent[0] = 34;
	TestTrue(TEXT("The last call"), Match.StepAfter(1) == TArray<uint16>{73});
	TestEqual(TEXT("Both hear it"), static_cast<int32>(Match.Last[0].Audience), 3);
	Match.Snapshot.AttackedHeadquarters = CoopParis::PlayerBit(2);
	TestTrue(TEXT("North calls"), Match.StepAfter(1) == TArray<uint16>{74});
	TestEqual(TEXT("Only the south player hears it"), static_cast<int32>(Match.Last[0].Audience), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopParisSpeechRootsTest, "RTS.Coop.Paris.Speech.RootAdvice", CoopParisSpeechTests::Flags)
bool FCoopParisSpeechRootsTest::RunTest(const FString&)
{
	constexpr uint16 Advice = 52;
	constexpr uint8 South = 1;
	constexpr uint8 North = 2;
	CoopParisSpeechTests::FMatch Match;
	// The players whom the advice reaches when these units shoot that nest.
	const auto Shoot = [&Match](const int32 Row, const uint8 Hitters, const int64 Seconds)
	{
		Match.Facts.NestHitters[Row] = Hitters;
		Match.StepAfter(Seconds);
		Match.Facts.NestHitters[Row] = 0;
		const FCoopParisSpokenCue* const Cue = Match.Last.FindByPredicate([](const FCoopParisSpokenCue& Line) { return Line.Cue == Advice; });
		return Cue ? static_cast<int32>(Cue->Audience) : 0;
	};
	for (FCoopParisNestRow& Nest : Match.Snapshot.Nests)
	{
		Nest.Phase = ECoopParisNestPhase::Alive;
		Nest.Roots = 4;
	}
	Match.StepAfter(1);
	TestEqual(TEXT("Nobody shoots"), Shoot(0, 0, 1), 0);
	TestEqual(TEXT("Only the player who shoots hears it"), Shoot(0, South, 1), 1);
	TestEqual(TEXT("Quiet within 25 s"), Shoot(0, South, 24), 0);
	TestEqual(TEXT("Again when no root fell"), Shoot(0, South, 1), 1);
	TestEqual(TEXT("Never a third time at one nest"), Shoot(0, South, 60), 0);
	TestEqual(TEXT("The other player hears it at the first hit"), Shoot(0, North, 1), 2);
	Match.Snapshot.Nests[0].Roots = 3;
	TestEqual(TEXT("Silent once a root fell"), Shoot(0, North, 60), 0);
	Match.Snapshot.Nests[1].Roots = 1;
	TestEqual(TEXT("One root is no reason"), Shoot(1, South, 60), 0);
	Match.Snapshot.Nests[1].Roots = 4;
	TestEqual(TEXT("The next nest"), Shoot(1, South, 60), 1);
	TestEqual(TEXT("The fourth time"), Shoot(1, South, 60), 1);
	TestEqual(TEXT("No fifth time"), Shoot(2, South, 60), 0);
	TestEqual(TEXT("The other player still hears it"), Shoot(2, North, 60), 2);

	CoopParisSpeechTests::FMatch Quiet;
	Quiet.Facts.TurnOverAt = Quiet.Facts.Now;
	Quiet.StepAfter(19);
	TestTrue(TEXT("Without a fight 20 s after the film"), Quiet.StepAfter(1).Contains(Advice));
	TestFalse(TEXT("Only once"), Quiet.StepAfter(60).Contains(Advice));
	Quiet.Snapshot.Nests[0].Roots = 4;
	Quiet.Facts.NestHitters[0] = CoopParis::BothPlayers;
	TestTrue(TEXT("Both shoot"), Quiet.StepAfter(1).Contains(Advice));
	TestEqual(TEXT("One line for both"), static_cast<int32>(Quiet.Last.Last().Audience), 3);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopParisSpeechMetroTest, "RTS.Coop.Paris.Speech.Metro", CoopParisSpeechTests::Flags)
bool FCoopParisSpeechMetroTest::RunTest(const FString&)
{
	CoopParisSpeechTests::FMatch Match;
	Match.Facts.OpeningOverAt = Match.Facts.Now;
	Match.StepAfter(2);
	TestTrue(TEXT("Nothing before two minutes"), Match.StepAfter(117).IsEmpty());
	TestTrue(TEXT("First call"), Match.StepAfter(1) == TArray<uint16>{79});
	TestTrue(TEXT("The advisor answers"), Match.StepAfter(8) == TArray<uint16>{80});
	Match.Snapshot.Metro = ECoopParisMetroState::Found;
	TestTrue(TEXT("Found"), Match.StepAfter(1) == TArray<uint16>{83});
	Match.Snapshot.Metro = ECoopParisMetroState::Opening;
	TestTrue(TEXT("Opening"), Match.StepAfter(1) == TArray<uint16>{84});
	Match.Snapshot.Metro = ECoopParisMetroState::Blocked;
	Match.Snapshot.MetroHeldMs = 5000;
	TestTrue(TEXT("Blocked"), Match.StepAfter(1) == TArray<uint16>{85});
	Match.Snapshot.Metro = ECoopParisMetroState::Freed;
	TestTrue(TEXT("Freed before the first nest"), Match.StepAfter(1) == TArray<uint16>{87});
	TestTrue(TEXT("Who they are"), Match.StepAfter(15) == TArray<uint16>{89});
	TestTrue(TEXT("No more calls"), Match.StepAfter(600).IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopParisSpeechHeartTest, "RTS.Coop.Paris.Speech.Heart", CoopParisSpeechTests::Flags)
bool FCoopParisSpeechHeartTest::RunTest(const FString&)
{
	CoopParisSpeechTests::FMatch Match;
	Match.Snapshot.Phase = ECoopParisPhase::MotherNest;
	Match.Snapshot.LivingArteries = CoopParis::Bit(ECoopParisCrown::Arc) | CoopParis::Bit(ECoopParisCrown::Tower);
	Match.Facts.BreakOverAt = Match.Facts.Now;
	TestTrue(TEXT("Two arteries"), Match.StepAfter(1) == TArray<uint16>{94});
	TestTrue(TEXT("Where to shoot"), Match.StepAfter(15) == TArray<uint16>{97});
	Match.Facts.bHasHeartImmuneHits = true;
	TestTrue(TEXT("The heart cannot be hurt yet"), Match.StepAfter(1) == TArray<uint16>{101});
	Match.StepAfter(60);
	TestTrue(TEXT("Told twice at most"), Match.StepAfter(600).IsEmpty());
	Match.Snapshot.LivingArteries = CoopParis::Bit(ECoopParisCrown::Tower);
	TestTrue(TEXT("The Arc's artery is cut"), Match.StepAfter(1) == TArray<uint16>{98});
	Match.Snapshot.LivingArteries = 0;
	TestTrue(TEXT("The last one is cut"), Match.StepAfter(1) == TArray<uint16>{103});
	constexpr int64 SurgeMs = 40000;
	Match.Snapshot.NextSurgeAt = Match.Facts.Now + SurgeMs;
	TestTrue(TEXT("Far away"), Match.StepAfter(34).IsEmpty());
	TestTrue(TEXT("Announced before it comes"), Match.StepAfter(1) == TArray<uint16>{104});
	Match.Snapshot.NextSurgeAt += 600;
	TestTrue(TEXT("Only once"), Match.StepAfter(1).IsEmpty());
	for (const uint16 Line : {105, 106, 104})
	{
		++Match.Facts.SurgeCount;
		Match.Snapshot.NextSurgeAt = Match.Facts.Now + SurgeMs;
		TestTrue(TEXT("Each surge, in turns"), Match.StepAfter(36) == TArray<uint16>{Line});
	}
	TestTrue(TEXT("Unknown health is not half"), Match.StepAfter(1).IsEmpty());
	Match.Snapshot.HeartPercent = 50;
	TestTrue(TEXT("Half"), Match.StepAfter(1) == TArray<uint16>{107});
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopParisSpeechBridge, "RTS.Coop.Paris.Speech.ConcordeBridge", CoopParisSpeechTests::Flags)

bool FCoopParisSpeechBridge::RunTest(const FString& Parameters)
{
	// Places of paris_A.layout.json.
	const FVector SouthBase(-12500, 29200, 0);
	const FVector NorthBase(13000, 24400, 0);
	const FVector Tower(-4300, -4900, 0);
	const FVector Arc(14000, 4000, 0);
	const FVector SovietBase(8500, -28500, 0);
	FCoopParisBridges Bridges;
	TestFalse(TEXT("A map without bridge points"), Bridges.GetLeadsOverLight(SouthBase, NorthBase));
	Bridges.Light = FVector(-140, 25000, 150);
	Bridges.Heavy = {FVector(600, -4400, 150), FVector(-3850, -20000, 150)};
	TestTrue(TEXT("To the other base"), Bridges.GetLeadsOverLight(SouthBase, NorthBase));
	TestTrue(TEXT("And back"), Bridges.GetLeadsOverLight(NorthBase, SouthBase));
	TestFalse(TEXT("On the same bank"), Bridges.GetLeadsOverLight(SouthBase, Tower));
	TestFalse(TEXT("The Tower wreck is shorter"), Bridges.GetLeadsOverLight(Tower, Arc));
	TestFalse(TEXT("Far west"), Bridges.GetLeadsOverLight(Tower, SovietBase));
	return true;
}

#endif
