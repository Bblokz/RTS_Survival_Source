// Copyright (C) Bas Blokzijl - All rights reserved.

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "RTS_Survival/GameUI/CameraTour/CameraTourMath.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderMission.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderFilms.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderIntro.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderMatchFilm.h"

namespace WorldBuilderMatchFilmTestsPrivate
{
	constexpr int32 Intro = 0;
	constexpr int32 Flight = 1;
	constexpr float ShotSeconds = 3.f;
	constexpr float CutShare = 0.4f;
	constexpr float MoveCm = 1000.f;

	double GetGroundZ(const FVector2D&)
	{
		return 0.0;
	}

	FWorldBuilderShot MakeShot(const int32 Number)
	{
		FWorldBuilderShot Shot;
		Shot.Flight = Number;
		Shot.Seconds = ShotSeconds;
		Shot.BlendSeconds = 0.f;
		Shot.To.Focus.X = MoveCm;
		return Shot;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderMatchFilmFlightTest, "RTS.WorldBuilder.MatchFilm.UsesOwnTimeline",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderMatchFilmFlightTest::RunTest(const FString& Parameters)
{
	using namespace WorldBuilderMatchFilmTestsPrivate;
	FWorldBuilderMission Map;
	Map.Shots = {MakeShot(Intro), MakeShot(Flight), MakeShot(Flight)};
	FWorldBuilderFilmClip& IntroTitle = Map.FilmClips.AddDefaulted_GetRef();
	IntroTitle.Film = Intro;
	IntroTitle.Text = TEXT("Intro title");
	FWorldBuilderFilmClip& FlightTitle = Map.FilmClips.AddDefaulted_GetRef();
	FlightTitle.Film = Flight;
	FlightTitle.Text = TEXT("Flight title");
	const FWorldBuilderFilm Film = FWorldBuilderMatchFilm::MakeFlight(Map, Flight, GetGroundZ);
	if (TestEqual(TEXT("The triggered flight has its own title"), Film.Clips.Num(), 1))
	{
		TestEqual(TEXT("The intro's title does not appear in the triggered flight"), Film.Clips[0].Text, FString(TEXT("Flight title")));
	}
	TestEqual(TEXT("Cues stop before the return to the player"), Film.ShotSeconds, ShotSeconds + ShotSeconds);
	TestTrue(TEXT("The camera stays in control during the return"), WorldBuilderIntro::GetFilmSeconds(Film) > Film.ShotSeconds);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderMatchFilmMissingTest, "RTS.WorldBuilder.MatchFilm.MissingFlight",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderMatchFilmMissingTest::RunTest(const FString& Parameters)
{
	using namespace WorldBuilderMatchFilmTestsPrivate;
	FWorldBuilderMission Map;
	const FWorldBuilderFilm Empty = FWorldBuilderMatchFilm::MakeFlight(Map, Intro, GetGroundZ);
	TestTrue(TEXT("An empty map has no intro"), Empty.Shots.IsEmpty() && Empty.Clips.IsEmpty() && Empty.ShotSeconds == 0.f);
	Map.Shots = {MakeShot(Intro), MakeShot(WorldBuilderShotLimits::MaxFlight)};
	const FWorldBuilderFilm Wrong = FWorldBuilderMatchFilm::MakeFlight(Map, INDEX_NONE, GetGroundZ);
	TestTrue(TEXT("No selection does not play the intro"), Wrong.Shots.IsEmpty() && Wrong.Clips.IsEmpty());
	const FWorldBuilderFilm Last = FWorldBuilderMatchFilm::MakeFlight(Map, WorldBuilderShotLimits::MaxFlight, GetGroundZ);
	TestEqual(TEXT("The last film number is still playable"), Last.Shots.Num(), 1);
	const FWorldBuilderFilm Beyond = FWorldBuilderMatchFilm::MakeFlight(Map, WorldBuilderShotLimits::MaxFlight + 1, GetGroundZ);
	TestTrue(TEXT("A film number above the limit plays nothing"), Beyond.Shots.IsEmpty() && Beyond.Clips.IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderMatchFilmSplitTest, "RTS.WorldBuilder.MatchFilm.SplitKeepsCameraMove",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderMatchFilmSplitTest::RunTest(const FString& Parameters)
{
	using namespace WorldBuilderMatchFilmTestsPrivate;
	FWorldBuilderShot Whole = MakeShot(Flight);
	FWorldBuilderShot First = Whole;
	First.WayEnd = CutShare;
	First.Seconds = ShotSeconds * CutShare;
	FWorldBuilderShot Second = Whole;
	Second.WayStart = CutShare;
	Second.Seconds = ShotSeconds - First.Seconds;
	const TArray<FMissionCameraTourShot> Uncut = WorldBuilderIntro::MakeTour({Whole}, GetGroundZ);
	const TArray<FMissionCameraTourShot> Split = WorldBuilderIntro::MakeTour({First, Second}, GetGroundZ);
	if (not TestEqual(TEXT("The two pieces both play"), Split.Num(), 2)
		|| not TestEqual(TEXT("The original shot plays"), Uncut.Num(), 1))
	{
		return false;
	}
	FCameraTourPose Before;
	Before.Focus.X = -MoveCm;
	constexpr float PlayerZoom = 1000.f;
	const float CutSeconds = First.Seconds;
	const FCameraTourPose UncutAtBlade = FCameraTourMath::GetShotPose(Uncut[0], Before, CutSeconds, PlayerZoom, 0.f);
	const FCameraTourPose EndOfFirst = FCameraTourMath::GetShotPose(Split[0], Before, CutSeconds, PlayerZoom, 0.f);
	const FCameraTourPose StartOfSecond = FCameraTourMath::GetShotPose(Split[1], Before, 0.f, PlayerZoom, 0.f);
	TestTrue(TEXT("The cut ends the first shot at the same place as the original move"), EndOfFirst.Focus.Equals(UncutAtBlade.Focus));
	TestTrue(TEXT("The next shot cuts to the same place without blending from the previous view"),
	         StartOfSecond.Focus.Equals(UncutAtBlade.Focus));
	return true;
}

#endif
