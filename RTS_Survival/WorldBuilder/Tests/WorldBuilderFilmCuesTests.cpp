// Copyright (C) Bas Blokzijl - All rights reserved.

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderFilmCues.h"

#include <limits>

namespace WorldBuilderFilmCuesTestsPrivate
{
	constexpr float FilmSeconds = 4.f;
	constexpr float HalfSecond = 0.5f;
	constexpr float OneSecond = 1.f;
	constexpr float TwoSeconds = 2.f;
	constexpr float SoundOffset = 0.75f;
	constexpr float NaN = std::numeric_limits<float>::quiet_NaN();
	constexpr float Infinity = std::numeric_limits<float>::infinity();

	FWorldBuilderFilmClip MakeSound(const float Start, const float Seconds)
	{
		FWorldBuilderFilmClip Clip;
		Clip.Track = EWorldBuilderFilmTrack::Sound;
		Clip.SoundId = TEXT("test");
		Clip.Start = Start;
		Clip.Seconds = Seconds;
		Clip.SoundOffset = SoundOffset;
		return Clip;
	}

	FWorldBuilderFilmClip MakeEffect(const float Start)
	{
		FWorldBuilderFilmClip Clip;
		Clip.Track = EWorldBuilderFilmTrack::World;
		Clip.Effect = EWorldBuilderFilmEffect::Explosion;
		Clip.Start = Start;
		Clip.Seconds = HalfSecond;
		return Clip;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderFilmCueZeroTest, "RTS.WorldBuilder.FilmCues.StartAtZero",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderFilmCueZeroTest::RunTest(const FString& Parameters)
{
	using namespace WorldBuilderFilmCuesTestsPrivate;
	FWorldBuilderFilmCues Cues;
	Cues.Begin({MakeEffect(0.f), MakeSound(0.f, TwoSeconds), MakeSound(0.f, TwoSeconds)}, FilmSeconds);
	TestTrue(TEXT("Previewing the first frame is silent"), Cues.Advance(0.f, false).Effects.IsEmpty());
	const FWorldBuilderFilmStep Frame = Cues.Advance(0.f, true);
	TestEqual(TEXT("Both sounds at the first frame start"), Frame.Starts.Num(), 2);
	TestEqual(TEXT("The explosion at zero happens once"), Frame.Effects.Num(), 1);
	TestTrue(TEXT("Showing the same frame leaves the explosion alone"), Cues.Advance(0.f, true).Effects.IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderFilmCueFromEdgeTest, "RTS.WorldBuilder.FilmCues.PlayFromTheEdge",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderFilmCueFromEdgeTest::RunTest(const FString& Parameters)
{
	using namespace WorldBuilderFilmCuesTestsPrivate;
	constexpr float Frame = 0.016f;
	FWorldBuilderFilmCues Cues;
	Cues.Begin({MakeEffect(OneSecond), MakeEffect(HalfSecond)}, FilmSeconds);
	TestTrue(TEXT("Showing the start of an explosion is silent"), Cues.Advance(OneSecond, false).Effects.IsEmpty());
	const FWorldBuilderFilmStep Step = Cues.Advance(OneSecond + Frame, true);
	TestTrue(TEXT("It explodes when the film goes on from there, and the one before it does not"), Step.Effects == TArray<int32>({0}));
	TestTrue(TEXT("Once"), Cues.Advance(OneSecond + Frame + Frame, true).Effects.IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderFilmCueLongFrameTest, "RTS.WorldBuilder.FilmCues.LongFrame",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderFilmCueLongFrameTest::RunTest(const FString& Parameters)
{
	using namespace WorldBuilderFilmCuesTestsPrivate;
	FWorldBuilderFilmCues Cues;
	Cues.Begin({MakeSound(HalfSecond, HalfSecond), MakeEffect(HalfSecond)}, FilmSeconds);
	Cues.Advance(0.f, true);
	const FWorldBuilderFilmStep Frame = Cues.Advance(FWorldBuilderFilmCues::JumpSeconds, true);
	TestTrue(TEXT("A sound that has already ended is silent"), Frame.Starts.IsEmpty());
	TestEqual(TEXT("The explosion that fell between frames still happens"), Frame.Effects.Num(), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderFilmCueJumpTest, "RTS.WorldBuilder.FilmCues.Jump",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderFilmCueJumpTest::RunTest(const FString& Parameters)
{
	using namespace WorldBuilderFilmCuesTestsPrivate;
	FWorldBuilderFilmCues Cues;
	Cues.Begin({MakeSound(0.f, FilmSeconds), MakeEffect(OneSecond)}, FilmSeconds);
	Cues.Advance(0.f, true);
	const FWorldBuilderFilmStep Forward = Cues.Advance(TwoSeconds, true);
	TestTrue(TEXT("Jumping over the explosion leaves it out"), Forward.Effects.IsEmpty());
	TestEqual(TEXT("The old sound stops when jumping forward"), Forward.Stops.Num(), 1);
	if (TestEqual(TEXT("The sound starts at the new playhead"), Forward.Starts.Num(), 1))
	{
		TestEqual(TEXT("The new place includes the trim"), Forward.Starts[0].SoundSeconds, SoundOffset + TwoSeconds);
	}
	const FWorldBuilderFilmStep Back = Cues.Advance(HalfSecond, true);
	if (TestEqual(TEXT("Jumping back restarts the sound"), Back.Starts.Num(), 1))
	{
		TestEqual(TEXT("The sound goes back with the playhead"), Back.Starts[0].SoundSeconds, SoundOffset + HalfSecond);
	}
	TestEqual(TEXT("Playing across the explosion after going back shows it"), Cues.Advance(OneSecond, true).Effects.Num(), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderFilmCuePauseTest, "RTS.WorldBuilder.FilmCues.PauseAndResume",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderFilmCuePauseTest::RunTest(const FString& Parameters)
{
	using namespace WorldBuilderFilmCuesTestsPrivate;
	FWorldBuilderFilmCues Cues;
	Cues.Begin({MakeSound(0.f, FilmSeconds), MakeEffect(HalfSecond)}, FilmSeconds);
	Cues.Advance(0.f, true);
	const FWorldBuilderFilmStep Paused = Cues.Advance(HalfSecond, false);
	TestEqual(TEXT("Pausing stops the playing sound"), Paused.Stops.Num(), 1);
	TestTrue(TEXT("Moving through an explosion while paused leaves it out"), Paused.Effects.IsEmpty());
	const FWorldBuilderFilmStep Resumed = Cues.Advance(HalfSecond, true);
	TestEqual(TEXT("Playing from the very moment of the explosion shows it"), Resumed.Effects.Num(), 1);
	if (TestEqual(TEXT("Resuming starts the sound"), Resumed.Starts.Num(), 1))
	{
		TestEqual(TEXT("The sound resumes from the playhead"), Resumed.Starts[0].SoundSeconds, SoundOffset + HalfSecond);
	}
	Cues.Advance(HalfSecond, false);
	Cues.Advance(HalfSecond, false);
	TestTrue(TEXT("Stopping there and going on does not replay it"), Cues.Advance(HalfSecond, true).Effects.IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderFilmCueCutoffTest, "RTS.WorldBuilder.FilmCues.ShotCutoff",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderFilmCueCutoffTest::RunTest(const FString& Parameters)
{
	using namespace WorldBuilderFilmCuesTestsPrivate;
	FWorldBuilderFilmCues Cues;
	Cues.Begin({MakeSound(0.f, TwoSeconds), MakeEffect(OneSecond), MakeSound(TwoSeconds, TwoSeconds)}, OneSecond);
	Cues.Advance(0.f, true);
	const FWorldBuilderFilmStep End = Cues.Advance(OneSecond, true);
	TestTrue(TEXT("The sound still playing stops on the last cut"), End.Stops == TArray<int32>{0});
	TestTrue(TEXT("The explosion on the far side of the cut is left out"), End.Effects.IsEmpty());
	TestTrue(TEXT("A sound beyond the shots never starts"), Cues.Advance(TwoSeconds, true).Starts.IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderFilmCueEndTest, "RTS.WorldBuilder.FilmCues.EndClearsSound",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderFilmCueEndTest::RunTest(const FString& Parameters)
{
	using namespace WorldBuilderFilmCuesTestsPrivate;
	FWorldBuilderFilmCues Cues;
	Cues.Begin({MakeEffect(0.f), MakeSound(0.f, TwoSeconds)}, FilmSeconds);
	Cues.Advance(0.f, true);
	TestTrue(TEXT("Ending a film stops its one playing sound"), Cues.End() == TArray<int32>{1});
	TestTrue(TEXT("Ending it again has no sound left to stop"), Cues.End().IsEmpty());
	TestTrue(TEXT("The ended film cannot start sound again"), Cues.Advance(0.f, true).Starts.IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderFilmCueEmptyTest, "RTS.WorldBuilder.FilmCues.EmptyFilm",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderFilmCueEmptyTest::RunTest(const FString& Parameters)
{
	using namespace WorldBuilderFilmCuesTestsPrivate;
	FWorldBuilderFilmCues Cues;
	Cues.Begin({}, FilmSeconds);
	const FWorldBuilderFilmStep Empty = Cues.Advance(0.f, true);
	TestTrue(TEXT("An empty film leaves the sound and picture alone"),
	         Empty.Starts.IsEmpty() && Empty.Stops.IsEmpty() && Empty.Effects.IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderFilmCueInvalidTimeTest, "RTS.WorldBuilder.FilmCues.InvalidTime",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderFilmCueInvalidTimeTest::RunTest(const FString& Parameters)
{
	using namespace WorldBuilderFilmCuesTestsPrivate;
	for (const float Invalid : {NaN, Infinity, -Infinity})
	{
		FWorldBuilderFilmCues Cues;
		Cues.Begin({MakeSound(0.f, TwoSeconds), MakeEffect(0.f)}, Invalid);
		const FWorldBuilderFilmStep InvalidLength = Cues.Advance(0.f, true);
		TestTrue(TEXT("An invalid film length plays nothing"), InvalidLength.Starts.IsEmpty() && InvalidLength.Effects.IsEmpty());
		Cues.Begin({MakeSound(0.f, TwoSeconds), MakeEffect(HalfSecond)}, FilmSeconds);
		Cues.Advance(0.f, true);
		const FWorldBuilderFilmStep InvalidClock = Cues.Advance(Invalid, true);
		TestTrue(TEXT("An invalid clock silences the film and shows no effects"),
		         InvalidClock.Stops.Num() == 1 && InvalidClock.Starts.IsEmpty() && InvalidClock.Effects.IsEmpty());
	}
	return true;
}

#endif
