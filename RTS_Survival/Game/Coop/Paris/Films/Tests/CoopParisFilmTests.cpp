// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Game/Coop/Paris/Films/CoopParisFilmQueue.h"

#include "RTS_Survival/Game/Coop/Paris/CoopParisEngine.h"

#include "LevelSequence.h"
#include "Misc/AutomationTest.h"
#include "RTS_Survival/Game/Coop/Paris/Films/CoopParisFilmLine.h"
#include "RTS_Survival/Game/Coop/Players/CoopPlayerWire.h"
#include "RTS_Survival/Game/Coop/Players/Films/CoopFilmCatalogue.h"
#include "RTS_Survival/Game/Net/Start/RTSStartWire.h"
#include "RTS_Survival/GameUI/HoldToConfirm/W_HoldToSkip.h"
#include "RTS_Survival/GameUI/Portrait/PortraitSubtitle/SubtitleTextTiming.h"
#include "UObject/Package.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace CoopParisFilmTests
{
	constexpr auto Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr int64 LengthMs = 20000;
	constexpr int32 ReturnMs = 1750;

	FCoopFilmClock ClockAt(const int64 Now)
	{
		FCoopFilmClock Clock;
		Clock.Now = Now;
		Clock.Generation = 1;
		Clock.Round = 1;
		Clock.bGuestConnected = true;
		return Clock;
	}

	void SetLengths(FCoopParisFilmQueue& Queue)
	{
		// The break film stands for one whose asset is missing.
		Queue.GetLength = [](const ECoopParisFilm Film) { return Film == ECoopParisFilm::Break ? 0 : LengthMs; };
	}

	/** A tour of one shot and the way back, as the Paris films without a title have. */
	FCoopFilmCut MakeCut()
	{
		FCoopFilmCut Cut;
		Cut.Settings.ReturnSeconds = ReturnMs / 1000.f;
		FCoopFilmShot& Tour = Cut.Shots.AddDefaulted_GetRef();
		Tour.Part = ECoopFilmPart::Tour;
		Tour.DurationMs = 8000;
		Tour.Shot.Seconds = 8.f;
		Tour.Shot.VoiceLineDelaySeconds = 0.5f;
		FCoopFilmShot& Return = Cut.Shots.AddDefaulted_GetRef();
		Return.Part = ECoopFilmPart::Return;
		Return.DurationMs = ReturnMs;
		return Cut;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopParisFilmQueueTest, "RTS.Coop.Paris.Films.Queue", CoopParisFilmTests::Flags)
bool FCoopParisFilmQueueTest::RunTest(const FString&)
{
	using namespace CoopParisFilmTests;
	FCoopParisFilmQueue Queue;
	SetLengths(Queue);
	Queue.Request(ECoopParisFilm::Opening);
	Queue.Request(ECoopParisFilm::TurnArc);
	Queue.Request(ECoopParisFilm::Opening);
	TestTrue(TEXT("Busy before the first step"), Queue.GetIsBusy());
	Queue.Step(ClockAt(1000));
	TestEqual(TEXT("Planned half a second ahead"), Queue.GetRow().Start, static_cast<int64>(1500));
	TestEqual(TEXT("Not started yet"), Queue.GetStartedAt(ECoopParisFilm::Opening), static_cast<int64>(0));
	TestTrue(TEXT("The screens belong to it already"), CoopParisFilmRows::GetHoldsScreens(Queue.GetRow(), 1000));
	Queue.Step(ClockAt(1600));
	TestEqual(TEXT("Started"), Queue.GetStartedAt(ECoopParisFilm::Opening), static_cast<int64>(1500));
	Queue.Step(ClockAt(21600));
	TestTrue(TEXT("Finished"), Queue.GetIsFinished(ECoopParisFilm::Opening));
	TestTrue(TEXT("The next one waits, so still busy"), Queue.GetIsBusy());
	Queue.Step(ClockAt(21700));
	TestEqual(TEXT("Second film"), Queue.GetRow().Film, ECoopParisFilm::TurnArc);
	TestEqual(TEXT("Second serial"), static_cast<int32>(Queue.GetRow().Serial), 2);
	Queue.Step(ClockAt(50000));
	Queue.Request(ECoopParisFilm::TurnArc);
	Queue.Step(ClockAt(50100));
	TestFalse(TEXT("No film plays twice"), Queue.GetIsBusy());
	TestEqual(TEXT("No new row"), static_cast<int32>(Queue.GetRow().Serial), 2);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopParisFilmMissingTest, "RTS.Coop.Paris.Films.MissingEndsAtOnce", CoopParisFilmTests::Flags)
bool FCoopParisFilmMissingTest::RunTest(const FString&)
{
	using namespace CoopParisFilmTests;
	FCoopParisFilmQueue Queue;
	SetLengths(Queue);
	Queue.Request(ECoopParisFilm::Break);
	TestTrue(TEXT("Finished at once"), Queue.GetIsFinished(ECoopParisFilm::Break));
	TestTrue(TEXT("With a start"), Queue.GetStartedAt(ECoopParisFilm::Break) > 0);
	TestFalse(TEXT("Holds nothing"), Queue.GetIsBusy());
	FCoopParisFilmQueue Unready;
	Unready.Request(ECoopParisFilm::Opening);
	TestTrue(TEXT("Without films at all"), Unready.GetIsFinished(ECoopParisFilm::Opening));
	Unready.Request(ECoopParisFilm::None);
	TestFalse(TEXT("None is no film"), Unready.GetIsFinished(ECoopParisFilm::None));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopParisFilmVoteTest, "RTS.Coop.Paris.Films.Votes", CoopParisFilmTests::Flags)
bool FCoopParisFilmVoteTest::RunTest(const FString&)
{
	using namespace CoopParisFilmTests;
	FCoopParisFilmQueue Queue;
	SetLengths(Queue);
	Queue.Request(ECoopParisFilm::Opening);
	Queue.Step(ClockAt(1000));
	Queue.Step(ClockAt(1600));
	Queue.Step(ClockAt(4000));
	Queue.Vote(2, 7, 1, 1);
	TestEqual(TEXT("A vote for another film"), static_cast<int32>(Queue.GetRow().Votes), 0);
	Queue.Vote(2, 1, 1, 1);
	TestEqual(TEXT("The guest alone"), static_cast<int32>(Queue.GetRow().Votes), 2);
	TestEqual(TEXT("Does not end it"), Queue.GetRow().Skip, static_cast<int64>(0));
	Queue.Vote(1, 1, 1, 1);
	TestEqual(TEXT("Both end it half a second later"), Queue.GetRow().Skip, static_cast<int64>(4500));
	Queue.Step(ClockAt(4500));
	TestTrue(TEXT("Finished"), Queue.GetIsFinished(ECoopParisFilm::Opening));
	FRTSStartWire Good = CoopPlayerWire::Vote(5);
	uint32 Serial = 0;
	TestTrue(TEXT("The guest's message"), CoopParisFilmRows::ReadVote(Good, Serial));
	TestEqual(TEXT("Carries the serial"), static_cast<int32>(Serial), 5);
	FRTSStartWire Short;
	Short.Put(5);
	TestFalse(TEXT("A damaged message"), CoopParisFilmRows::ReadVote(Short, Serial));
	FRTSStartWire Long = CoopPlayerWire::Vote(5);
	Long.Put(1, 1);
	TestFalse(TEXT("A message with too much in it"), CoopParisFilmRows::ReadVote(Long, Serial));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopParisFilmRowTest, "RTS.Coop.Paris.Films.Rows", CoopParisFilmTests::Flags)
bool FCoopParisFilmRowTest::RunTest(const FString&)
{
	using namespace CoopParisFilmTests;
	FCoopParisFilmQueue Queue;
	SetLengths(Queue);
	Queue.Request(ECoopParisFilm::Victory);
	for (const int64 Now : {1000, 1600, 9000, 30000})
	{
		Queue.Step(ClockAt(Now));
		const FCoopFilmState State = CoopParisFilmRows::MakeState(Queue.GetRow());
		TestTrue(TEXT("Every row is a state that the presenter accepts"), State.Valid());
		TestEqual(TEXT("With the length of the cut"), State.End - State.Start, LengthMs);
		TestTrue(TEXT("And comes back the same"), CoopParisFilmRows::MakeRow(ECoopParisFilm::Victory, 1, State) == Queue.GetRow());
	}
	TestFalse(TEXT("A finished film holds nothing"), CoopParisFilmRows::GetHoldsScreens(Queue.GetRow(), 9000));
	TestFalse(TEXT("Nor does the empty row"), CoopParisFilmRows::GetHoldsScreens(FCoopParisFilmRow(), 0));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopParisFilmBerlinTest, "RTS.Coop.Paris.Films.BerlinDataAcceptsParisCut", CoopParisFilmTests::Flags)
bool FCoopParisFilmBerlinTest::RunTest(const FString&)
{
	const UCoopFilmCatalogue* const Berlin = LoadObject<UCoopFilmCatalogue>(nullptr,
		TEXT("/Game/RTS_Survival/Blueprints/Missions/COOP/Coop_Berlin/Films/DA_CoopBerlin_Films.DA_CoopBerlin_Films"));
	if (not TestNotNull(TEXT("Berlin's films"), Berlin))
	{
		return false;
	}
	UCoopFilmCatalogue* const Copy = DuplicateObject<UCoopFilmCatalogue>(Berlin, GetTransientPackage());
	Copy->ClearFlags(RF_Public | RF_Standalone);
	Copy->Hold.LoadSynchronous();
	Copy->Overlay.LoadSynchronous();
	Copy->Camera.Sequence.LoadSynchronous();
	Copy->Opening = CoopParisFilmTests::MakeCut();
	TestTrue(TEXT("Complete with another opening"), Copy->Ready());
	TestEqual(TEXT("And the length of that one"), Copy->Cut(FCoopFilmDirector::Opening).Duration(), static_cast<int64>(9750));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopParisFilmLineTest, "RTS.Coop.Paris.Films.UnrecordedLines", CoopParisFilmTests::Flags)
bool FCoopParisFilmLineTest::RunTest(const FString&)
{
	const FCoopFilmCut Cut = CoopParisFilmTests::MakeCut();
	TestFalse(TEXT("Not before its delay"), FCoopParisFilmLine::Find(Cut, ECoopParisFilm::DefeatSouth, 400).IsSet());
	const TOptional<FCoopParisFilmMoment> Moment = FCoopParisFilmLine::Find(Cut, ECoopParisFilm::DefeatSouth, 2500);
	if (TestTrue(TEXT("In the shot"), Moment.IsSet()))
	{
		TestEqual(TEXT("The south line"), static_cast<int32>(Moment->Cue), 122);
		TestEqual(TEXT("Two seconds in"), Moment->Spoken, 2.f);
		TestEqual(TEXT("The rest of the shot"), Moment->Available, 7.5f);
	}
	TestFalse(TEXT("Nothing on the way back"), FCoopParisFilmLine::Find(Cut, ECoopParisFilm::DefeatSouth, 9000).IsSet());
	const FString Text = TEXT("This is Paris, Kommandant. No atom bomb ever fell here. And still the city is dead.");
	constexpr float Room = 7.5f;
	TestTrue(TEXT("Too long at the usual pace"), SubtitleTextTiming::GetSeconds(SubtitleTextTiming::MakeSentences(Text)) > Room);
	TestEqual(TEXT("Fits into the shot"), SubtitleTextTiming::GetSeconds(FCoopParisFilmLine::Fit(Text, Room)), Room, 0.01f);
	return true;
}

#endif
