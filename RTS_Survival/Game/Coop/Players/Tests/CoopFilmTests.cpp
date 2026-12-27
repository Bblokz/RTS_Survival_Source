#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "../CoopPlayers.h"
#include "../Films/CoopFilmCatalogue.h"
#include "RTS_Survival/GameUI/CameraTour/CameraTourMath.h"
#include "RTS_Survival/GameUI/LocationIntro/LocationIntroCamera.h"
#include "Sound/SoundWave.h"

// The expected numbers are worked out by hand from the single-player Berlin tour, not read back from the code.
namespace CoopFilmTests
{
	constexpr auto Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr float Arm = 4500;
	constexpr float Height = 1000;
	constexpr float Return = 1.75f;
	constexpr float Near = 0.05f;

	TArray<FMissionCameraTourShot> ZooTour()
	{
		TArray<FMissionCameraTourShot> Shots;
		auto& Tower = Shots.AddDefaulted_GetRef();
		Tower.FocusStart = FVector(-12125, -41389, 0);
		Tower.FocusEnd = FVector(-14625, -43889, 0);
		Tower.YawStart = -100;
		Tower.YawEnd = -80;
		Tower.Seconds = 7;
		Tower.BlendInSeconds = 1.5f;
		Tower.RevealRadius = 4500;
		auto& Relay = Shots.AddDefaulted_GetRef();
		Relay.FocusStart = Relay.FocusEnd = FVector(-10500, -43000, 0);
		Relay.YawStart = -80;
		Relay.YawEnd = -45;
		Relay.Seconds = 11;
		Relay.BlendInSeconds = 1.5f;
		Relay.RevealRadius = 4500;
		return Shots;
	}

	FCameraTourPose Player()
	{
		FCameraTourPose Pose;
		Pose.Focus = FVector(0, 0, Height);
		Pose.ArmLength = Arm;
		Pose.PawnHeight = Height;
		return Pose;
	}

	void AddPart(FCoopFilmCut& Cut, const ECoopFilmPart Part, const int32 Milliseconds)
	{
		constexpr float Second = 1000;
		auto& Row = Cut.Shots.AddDefaulted_GetRef();
		Row.Part = Part;
		Row.DurationMs = Milliseconds;
		Row.Shot.Seconds = Milliseconds / Second;
		if (Part == ECoopFilmPart::Live)
		{
			Row.Shot.VoiceLine = NewObject<USoundWave>();
			Row.Shot.VoiceLinePortrait = ERTSPortraitTypes::GermanAnnouncer;
		}
	}

	void FillOpening(FCoopFilmCut& Cut)
	{
		Cut.Settings.ReturnSeconds = Return;
		AddPart(Cut, ECoopFilmPart::Intro, 7000);
		AddPart(Cut, ECoopFilmPart::Live, 37000);
		AddPart(Cut, ECoopFilmPart::Tour, 7000);
		AddPart(Cut, ECoopFilmPart::Tour, 11000);
		AddPart(Cut, ECoopFilmPart::Return, 1750);
		AddPart(Cut, ECoopFilmPart::Live, 16127);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopFilmPoseTest, "RTS.Coop.Players.FilmPose", CoopFilmTests::Flags)

bool FCoopFilmPoseTest::RunTest(const FString& Parameters)
{
	using namespace CoopFilmTests;
	const auto Shots = ZooTour();
	const auto At = [&Shots](const float Elapsed)
	{
		return FCameraTourMath::GetTourPose(Shots, Return, Player(), Height, Elapsed);
	};
	TestEqual(TEXT("0% leaves from the player"), At(0).Focus, FVector(0, 0, Height), Near);
	TestEqual(TEXT("half blend"), At(0.75f).Focus.X, -6097.58, 0.1);
	TestEqual(TEXT("25% focus"), At(1.75f).Focus, FVector(-12491.12, -41755.12, 0), Near);
	TestEqual(TEXT("25% yaw"), At(1.75f).Yaw, -97.0711f, 0.01f);
	TestEqual(TEXT("50% focus"), At(3.5f).Focus, FVector(-13375, -42639, 0), Near);
	TestEqual(TEXT("50% yaw"), At(3.5f).Yaw, -90.f, 0.01f);
	TestEqual(TEXT("100% is where the next shot leaves"), At(7).Focus, FVector(-14625, -43889, 0), Near);
	TestEqual(TEXT("second shot"), At(12.5f).Focus, FVector(-10500, -43000, 0), Near);
	TestEqual(TEXT("second yaw"), At(12.5f).Yaw, -62.5f, 0.01f);
	TestEqual(TEXT("own zoom"), At(12.5f).ArmLength, Arm);
	TestEqual(TEXT("half way home"), At(18.875f).Focus, FVector(-5250, -21500, Height / 2), Near);
	TestEqual(TEXT("home"), At(19.75f).Focus, FVector(0, 0, Height), Near);
	FCameraTourPose Ground;
	Ground.PawnHeight = Height;
	TestEqual(TEXT("focus in the middle of the screen"),
		FCameraTourMath::GetPawnLocation(Ground, FRotator(-60, 0, 0)), FVector(-577.35, 0, Height), Near);
	TestEqual(TEXT("own pose maps onto itself"),
		FCameraTourMath::GetPawnLocation(Player(), FRotator(-60, 0, 0)), FVector(0, 0, Height), Near);
	TestEqual(TEXT("overlapping fog circles, each place once"), FCameraTourMath::GetReveals(Shots).Num(), 3);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopFilmEffectTest, "RTS.Coop.Players.FilmEffects", CoopFilmTests::Flags)

bool FCoopFilmEffectTest::RunTest(const FString& Parameters)
{
	constexpr float Close = 0.001f;
	constexpr float Total = 19.75f;
	constexpr float Return = CoopFilmTests::Return;
	TestEqual(TEXT("bars start outside"), FCameraTourMath::GetBarsShown(0, Total, Return), 0.f, Close);
	TestEqual(TEXT("bars half in"), FCameraTourMath::GetBarsShown(0.4f, Total, Return), 0.875f, Close);
	TestEqual(TEXT("bars in"), FCameraTourMath::GetBarsShown(9, Total, Return), 1.f, Close);
	TestEqual(TEXT("bars half out"), FCameraTourMath::GetBarsShown(19.35f, Total, Return), 0.5f, Close);
	TestEqual(TEXT("caption waits"), FCameraTourMath::GetCaptionShown(0.35f, 7), 0.f, Close);
	TestEqual(TEXT("caption half in"), FCameraTourMath::GetCaptionShown(0.7f, 7), 0.5f, Close);
	TestEqual(TEXT("caption half out"), FCameraTourMath::GetCaptionShown(6.7f, 7), 0.5f, Close);
	TestEqual(TEXT("caption gone"), FCameraTourMath::GetCaptionShown(7, 7), 0.f, Close);
	TestEqual(TEXT("title drift half way"), FLocationIntroCamera::GetDriftAlpha(3.5f, 7), 0.5f, Close);
	TestEqual(TEXT("title drift done"), FLocationIntroCamera::GetDriftAlpha(7, 7), 1.f, Close);
	FLocationIntroPanSettings Pan;
	Pan.YawDegrees = 10;
	Pan.bReturnToStartRotation = true;
	Pan.ReturnSeconds = 1.6f;
	TestEqual(TEXT("pan half out"), FLocationIntroCamera::GetPanOffset(Pan, 2.7f, 7).Yaw, 5.0, 0.001);
	TestEqual(TEXT("pan out"), FLocationIntroCamera::GetPanOffset(Pan, 5.4f, 7).Yaw, 10.0, 0.001);
	TestEqual(TEXT("pan back"), FLocationIntroCamera::GetPanOffset(Pan, 7, 7).Yaw, 0.0, 0.001);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopFilmPartsTest, "RTS.Coop.Players.FilmParts", CoopFilmTests::Flags)

bool FCoopFilmPartsTest::RunTest(const FString& Parameters)
{
	using namespace CoopFilmTests;
	FCoopFilmCut Cut;
	FillOpening(Cut);
	TestTrue(TEXT("opening is complete"), Cut.Ready());
	TestEqual(TEXT("length"), Cut.Duration(), int64(79877));
	const int64 Offsets[] = {3000, 7000, 44000, 51001, 62000, 63750};
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(Offsets); ++Index)
	{
		int64 Local = 0;
		TestEqual(TEXT("seek into every part"), Cut.Segment(Offsets[Index], Local), Index);
	}
	TestEqual(TEXT("first window"), Cut.LiveAfter(0).From, int64(7000));
	TestEqual(TEXT("still the first"), Cut.LiveAfter(43999).Until, int64(44000));
	TestEqual(TEXT("second window"), Cut.LiveAfter(44000).From, int64(63750));
	TestEqual(TEXT("no window left"), Cut.LiveAfter(79877).Until, int64(0));
	TArray<FMissionCameraTourShot> Tour;
	TestEqual(TEXT("tour begin"), Cut.CollectTour(Tour), int64(44000));
	TestEqual(TEXT("tour shots"), Tour.Num(), 2);
	auto Broken = Cut;
	Broken.Shots[4].DurationMs = 1000;
	TestFalse(TEXT("return must match the tour settings"), Broken.Ready());
	Broken = Cut;
	Broken.Shots.RemoveAt(4);
	TestFalse(TEXT("tour needs a return"), Broken.Ready());
	Broken = Cut;
	Broken.Shots[1].Shot.VoiceLine = nullptr;
	TestFalse(TEXT("live part needs a line"), Broken.Ready());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopFilmLiveTest, "RTS.Coop.Players.FilmLiveWindow", CoopFilmTests::Flags)

bool FCoopFilmLiveTest::RunTest(const FString& Parameters)
{
	auto* Data = NewObject<UCoopFilmCatalogue>();
	CoopFilmTests::FillOpening(Data->Opening);
	FCoopPlayers Host;
	FCoopPlayers Guest;
	Host.Catalogue = Data;
	Guest.Catalogue = Data;
	auto& Films = Host.Films;
	Films.Duration = [Data](uint8) { return Data->Opening.Duration(); };
	Films.Live = [Data](uint8, const int64 Offset) { return Data->Opening.LiveAfter(Offset); };
	FCoopFilmClock Clock = {0, 1.0, 1, 1, false, true};
	const auto StepTo = [&](const int64 Now)
	{
		Clock.Now = Now;
		Films.Step(Clock);
		Host.Clock = Guest.Clock = Clock;
		TestTrue(TEXT("guest follows"), Guest.ReadJournal(Host.JournalFilm(Films.State())));
	};
	const FCoopFilmVote Vote = {1, 1, 1, true};
	Films.RequestFilm({FCoopFilmDirector::Opening, 1, 0, 0});
	StepTo(0);
	StepTo(500);
	StepTo(7499);
	TestTrue(TEXT("title holds the orders"), Films.BlocksOrders());
	StepTo(7500);
	TestFalse(TEXT("orders open"), Films.BlocksOrders());
	TestTrue(TEXT("guest knows"), Guest.OpeningLive() && not Guest.Blocked());
	TestFalse(TEXT("no vote in a window"), Films.Vote(1, Vote));
	TestTrue(TEXT("film still runs"), Films.State().Running(Clock.Now));
	StepTo(44500);
	TestTrue(TEXT("tour takes the screen"), Films.BlocksOrders() && Guest.Blocked());
	TestEqual(TEXT("next window"), Films.State().LiveFrom, int64(64250));
	TestFalse(TEXT("prompt was not up long enough"), Films.Vote(1, Vote));
	StepTo(45500);
	TestTrue(TEXT("vote in the tour"), Films.Vote(1, Vote));
	StepTo(64250);
	TestFalse(TEXT("closing line leaves the orders"), Films.BlocksOrders());
	TestEqual(TEXT("first vote stays"), int32(Films.State().Votes), 1);
	FCoopPlayers Returning;
	Returning.Catalogue = Data;
	Returning.Clock = Clock;
	TestTrue(TEXT("rejoin inside a window"), Returning.ReadJournal(Host.JournalFilm(Films.State()))
		&& Returning.OpeningLive());
	StepTo(80377);
	TestTrue(TEXT("finished"), Films.State().Phase == ECoopFilmPhase::Finished);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopFilmSkipAllTest, "RTS.Coop.Players.FilmSkipAll", CoopFilmTests::Flags)

bool FCoopFilmSkipAllTest::RunTest(const FString& Parameters)
{
	auto* Data = NewObject<UCoopFilmCatalogue>();
	CoopFilmTests::FillOpening(Data->Opening);
	FCoopPlayers Host;
	FCoopPlayers Guest;
	FCoopPlayers Watching;
	Host.Catalogue = Data;
	Guest.Catalogue = Data;
	Watching.Catalogue = Data;
	Guest.Films.bSkipAll = true;
	auto& Films = Host.Films;
	Films.bSkipAll = true;
	Films.Duration = [](uint8) { return int64(9000); };
	int32 Ends = 0;
	Films.Finished = [&Ends](uint32, ECoopFilmEnd) { ++Ends; };
	FCoopFilmClock Clock = {100, 1.0, 1, 1, false, true};
	const auto StepTo = [&](const int64 Now)
	{
		Clock.Now = Now;
		Films.Step(Clock);
		Host.Clock = Guest.Clock = Clock;
		TestFalse(TEXT("never holds the orders"), Films.BlocksOrders());
		TestTrue(TEXT("valid row"), Films.State().Valid());
		TestTrue(TEXT("guest follows"), Guest.ReadJournal(Host.JournalFilm(Films.State())));
	};
	constexpr uint64 Aircraft = 8;
	constexpr int64 LiftOff = 5000;
	Films.RequestFilm({FCoopFilmDirector::Opening, 1, 0, 0});
	Films.RequestFilm({FCoopFilmDirector::Reichstag, 2, 0, 0});
	StepTo(100);
	TestEqual(TEXT("no lead"), Films.State().Start, int64(100));
	TestEqual(TEXT("no length"), Films.State().End, int64(100));
	TestFalse(TEXT("a machine that did not vote refuses the row"),
		Watching.ReadJournal(Host.JournalFilm(Films.State())));
	StepTo(101);
	TestEqual(TEXT("opening ended"), Ends, 1);
	StepTo(102);
	StepTo(103);
	TestEqual(TEXT("alarm ended"), Ends, 2);
	TestTrue(TEXT("take-off accepted"), Films.RequestFilm({FCoopFilmDirector::Sturmovik, 3, LiftOff, Aircraft}));
	StepTo(104);
	TestEqual(TEXT("take-off keeps its time"), Films.State().Start, LiftOff);
	StepTo(LiftOff - 1);
	TestEqual(TEXT("not before lift-off"), Ends, 2);
	StepTo(LiftOff);
	TestEqual(TEXT("take-off ended"), Ends, 3);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopFilmStateTest, "RTS.Coop.Players.FilmStateValid", CoopFilmTests::Flags)

bool FCoopFilmStateTest::RunTest(const FString& Parameters)
{
	FCoopFilmState State;
	State.Instance = 1;
	State.Cue = FCoopFilmDirector::Opening;
	State.Phase = ECoopFilmPhase::Playing;
	State.Start = 1000;
	State.End = 9000;
	TestTrue(TEXT("no window"), State.Valid());
	State.LiveFrom = 2000;
	State.LiveUntil = 4000;
	TestTrue(TEXT("window"), State.Valid());
	TestTrue(TEXT("window is no film"), State.Live(2000) && not State.Active(2000) && State.Active(4000));
	State.LiveUntil = 2000;
	TestFalse(TEXT("empty window"), State.Valid());
	State.LiveUntil = 9001;
	TestFalse(TEXT("window past the end"), State.Valid());
	State.LiveFrom = 999;
	State.LiveUntil = 4000;
	TestFalse(TEXT("window before the start"), State.Valid());
	State.LiveFrom = State.LiveUntil = 0;
	State.End = 999;
	TestFalse(TEXT("ends before it starts"), State.Valid());
	State.End = 1000;
	TestTrue(TEXT("no length at all"), State.Valid() && not State.Running(1000));
	return true;
}
#endif
