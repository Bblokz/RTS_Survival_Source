// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include <limits>

#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderFilmTimeline.h"

namespace WorldBuilderFilmTimelineTestsPrivate
{
	using EKind = EWorldBuilderFilmItem;
	using EGrip = EWorldBuilderFilmGrip;

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr float SampleStep = 0.125f;
	constexpr float SamplePastEnd = 1.f;
	constexpr float PositionTolerance = 0.1f;
	constexpr float AngleTolerance = 0.01f;
	constexpr float NaN = std::numeric_limits<float>::quiet_NaN();
	constexpr float Infinity = std::numeric_limits<float>::infinity();

	FWorldBuilderShot MakeShot(const float Seconds, const int32 Film = 0)
	{
		FWorldBuilderShot Shot;
		Shot.Seconds = Seconds;
		Shot.Flight = Film;
		return Shot;
	}

	FWorldBuilderMission MakeMovingFilm()
	{
		FWorldBuilderShot Moving = MakeShot(8.f);
		Moving.From = {FVector2D(500.0, -250.0), 165.f, -80.f, 5000.f};
		Moving.To = {FVector2D(2500.0, 750.0), -165.f, -45.f, 8000.f};
		Moving.Caption = TEXT("The hills");
		Moving.BlendSeconds = 3.f;
		Moving.WayStart = 0.15f;
		Moving.WayEnd = 0.85f;
		FWorldBuilderShot Last = MakeShot(3.f);
		Last.From.Focus = FVector2D(3000.0, 1500.0);
		Last.To = Last.From;

		FWorldBuilderMission Mission;
		Mission.Shots = {MakeShot(2.f), Moving, Last};
		return Mission;
	}

	bool AreViewsNear(const FWorldBuilderView& A, const FWorldBuilderView& B)
	{
		return A.Focus.Equals(B.Focus, PositionTolerance)
			&& FMath::Abs(FMath::FindDeltaAngleDegrees(A.Yaw, B.Yaw)) <= AngleTolerance
			&& FMath::IsNearlyEqual(A.Pitch, B.Pitch, AngleTolerance)
			&& FMath::IsNearlyEqual(A.DistanceCm, B.DistanceCm, PositionTolerance);
	}

	void CheckFilmViews(FAutomationTestBase& Test, const TArray<FWorldBuilderShot>& Original, const TArray<FWorldBuilderShot>& Cut,
	                    const float ChangedStart, const float ChangedEnd)
	{
		const FWorldBuilderView Before;
		const float End = WorldBuilderShots::GetTotalSeconds(Original) + SamplePastEnd;
		for (float Time = 0.f; Time <= End; Time += SampleStep)
		{
			if (Time < ChangedStart || Time >= ChangedEnd)
			{
				Test.TestTrue(FString::Printf(TEXT("The same view at %.3f seconds"), Time),
					AreViewsNear(WorldBuilderShots::GetViewAt(Original, Before, Time), WorldBuilderShots::GetViewAt(Cut, Before, Time)));
			}
		}
	}

	FWorldBuilderFilmClip MakeSound()
	{
		FWorldBuilderFilmClip Sound;
		Sound.Track = EWorldBuilderFilmTrack::Voice;
		Sound.SoundId = TEXT("Radio");
		Sound.Start = 4.f;
		Sound.Seconds = 6.f;
		Sound.SoundOffset = 2.f;
		Sound.FadeIn = 1.f;
		Sound.FadeOut = 2.f;
		return Sound;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderTimelineEmptyTest, "RTS.WorldBuilder.TimelineEmpty",
	WorldBuilderFilmTimelineTestsPrivate::Flags)

bool FWorldBuilderTimelineEmptyTest::RunTest(const FString&)
{
	using namespace WorldBuilderFilmTimeline;
	using namespace WorldBuilderFilmTimelineTestsPrivate;
	FWorldBuilderMission Mission;
	const FWorldBuilderFilmItem Missing(EKind::Shot, 12);
	TestEqual(TEXT("An empty film has no length"), GetLastSeconds(Mission, 0), 0.f);
	TestEqual(TEXT("An empty film has no shot under the cursor"), FindShotAt(Mission, 0, 1.f), INDEX_NONE);
	TestTrue(TEXT("An empty row needs no lanes"), FindLanes(Mission, 0, EWorldBuilderFilmTrack::Title).IsEmpty());
	TestFalse(TEXT("A missing shot cannot be chosen"), GetIsValid(Mission, Missing));
	TestFalse(TEXT("A missing shot cannot be moved"), MoveShot(Mission, Missing.Index, 0).GetIsSet());
	TestFalse(TEXT("A missing shot cannot be split"), Split(Mission, Missing, 2.f).GetIsSet());
	TestFalse(TEXT("A missing shot cannot be copied"), Duplicate(Mission, Missing).GetIsSet());
	Remove(Mission, Missing);
	Trim(Mission, Missing, EGrip::EndEdge, 2.f, 0.f);
	TestTrue(TEXT("Commands on empty space leave the film empty"), Mission.Shots.IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderTimelineFilmLengthTest, "RTS.WorldBuilder.TimelineFilmLength",
	WorldBuilderFilmTimelineTestsPrivate::Flags)

bool FWorldBuilderTimelineFilmLengthTest::RunTest(const FString&)
{
	using namespace WorldBuilderFilmTimeline;
	using namespace WorldBuilderFilmTimelineTestsPrivate;
	FWorldBuilderMission Mission;
	Mission.Shots = {MakeShot(4.f), MakeShot(30.f, 1), MakeShot(3.f)};
	FWorldBuilderFilmClip Title;
	Title.Start = 8.f;
	AddClip(Mission, Title);
	TestEqual(TEXT("Only camera shots in this film count toward play time"), GetFilmSeconds(Mission, 0), 7.f);
	TestEqual(TEXT("The timeline includes the title after the film"), GetLastSeconds(Mission, 0), Title.GetEnd());
	TestEqual(TEXT("Showing everything shows that title too"), GetShownSeconds(Mission, 0), Title.GetEnd());
	FWorldBuilderFilmClip Music;
	Music.Track = EWorldBuilderFilmTrack::Music;
	Music.SoundId = TEXT("Song");
	Music.Seconds = 200.f;
	AddClip(Mission, Music);
	TestEqual(TEXT("But not the rest of a song that began during the film"), GetShownSeconds(Mission, 0), Title.GetEnd());
	TestEqual(TEXT("A cut belongs to the new shot"), FindShotAt(Mission, 0, 4.f), 2);
	TestEqual(TEXT("Past the film the last shot remains"), FindShotAt(Mission, 0, 9.f), 2);
	TestEqual(TEXT("The next film does not add a camera gap"), GetStart(Mission, FWorldBuilderFilmItem(EKind::Shot, 2)), 4.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderTimelineLanesTest, "RTS.WorldBuilder.TimelineLanes",
	WorldBuilderFilmTimelineTestsPrivate::Flags)

bool FWorldBuilderTimelineLanesTest::RunTest(const FString&)
{
	using namespace WorldBuilderFilmTimeline;
	FWorldBuilderMission Mission;
	FWorldBuilderFilmClip Late;
	Late.Start = 4.f;
	const FWorldBuilderFilmItem LateItem = AddClip(Mission, Late);
	FWorldBuilderFilmClip Early;
	Early.Start = 1.f;
	const FWorldBuilderFilmItem First = AddClip(Mission, Early);
	const FWorldBuilderFilmItem Second = AddClip(Mission, Early);
	FWorldBuilderFilmClip Other = Early;
	Other.Film = 1;
	AddClip(Mission, Other);
	const TMap<int32, int32> Lanes = FindLanes(Mission, 0, EWorldBuilderFilmTrack::Title);
	TestEqual(TEXT("Only pieces from the open film appear"), Lanes.Num(), 3);
	TestEqual(TEXT("The earlier title is on top"), Lanes.FindRef(First.Index), 0);
	TestEqual(TEXT("An overlapping title is underneath"), Lanes.FindRef(Second.Index), 1);
	TestEqual(TEXT("The top lane is free at the previous title's end"), Lanes.FindRef(LateItem.Index), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderTimelineSnapTest, "RTS.WorldBuilder.TimelineSnap",
	WorldBuilderFilmTimelineTestsPrivate::Flags)

bool FWorldBuilderTimelineSnapTest::RunTest(const FString&)
{
	using namespace WorldBuilderFilmTimeline;
	FWorldBuilderMission Mission;
	FWorldBuilderFilmClip Title;
	Title.Start = 4.f;
	const FWorldBuilderFilmItem Moving = AddClip(Mission, Title);
	FWorldBuilderFilmMarker Marker;
	Marker.Seconds = 8.f;
	AddMarker(Mission, Marker);
	constexpr float Reach = 0.25f;
	const FWorldBuilderFilmSnap Self = Snap(Mission, 0, 4.125f, Moving, TOptional<float>(), Reach);
	TestFalse(TEXT("The clip does not stick to its old edge"), Self.Line.IsSet());
	const FWorldBuilderFilmSnap Magnet = SnapPiece(Mission, 0, 4.875f, Title.Seconds, Moving, TOptional<float>(), Reach);
	TestEqual(TEXT("The nearer back edge decides the new start"), Magnet.Seconds, 5.f);
	TestTrue(TEXT("The guide is where the back edge lands"), Magnet.Line.IsSet() && Magnet.Line.GetValue() == Marker.Seconds);
	const FWorldBuilderFilmSnap PastReach = Snap(Mission, 0, 8.5f, Moving, TOptional<float>(), Reach);
	TestFalse(TEXT("A distant marker does not pull the clip"), PastReach.Line.IsSet());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderTimelineInvalidTimeTest, "RTS.WorldBuilder.TimelineInvalidTime",
	WorldBuilderFilmTimelineTestsPrivate::Flags)

bool FWorldBuilderTimelineInvalidTimeTest::RunTest(const FString&)
{
	using namespace WorldBuilderFilmTimeline;
	using namespace WorldBuilderFilmTimelineTestsPrivate;
	FWorldBuilderMission Mission = MakeMovingFilm();
	FWorldBuilderFilmMarker Marker;
	Marker.Seconds = 2.f;
	const FWorldBuilderFilmItem Flag = AddMarker(Mission, Marker);
	const FWorldBuilderFilmItem Shot(EKind::Shot, 1);
	const FWorldBuilderMission Before = Mission;
	SetStart(Mission, Flag, NaN);
	Trim(Mission, Shot, EGrip::EndEdge, Infinity, 0.f);
	TestFalse(TEXT("An infinite cut cannot make a new shot"), Split(Mission, Shot, Infinity).GetIsSet());
	TestEqual(TEXT("An unknown time cannot find a shot"), FindShotAt(Mission, 0, NaN), INDEX_NONE);
	TestTrue(TEXT("Bad times leave every item as it was"), Mission == Before);
	TestFalse(TEXT("A broken reach cannot pull everything to the magnet"), Snap(Mission, 0, 10.f, Flag, {}, Infinity).Line.IsSet());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderTimelineShotSplitTest, "RTS.WorldBuilder.TimelineShotSplit",
	WorldBuilderFilmTimelineTestsPrivate::Flags)

bool FWorldBuilderTimelineShotSplitTest::RunTest(const FString&)
{
	using namespace WorldBuilderFilmTimeline;
	using namespace WorldBuilderFilmTimelineTestsPrivate;
	constexpr float Cut = 6.f;
	FWorldBuilderMission Mission = MakeMovingFilm();
	const TArray<FWorldBuilderShot> Before = Mission.Shots;
	const FWorldBuilderFilmItem First(EKind::Shot, 1);
	const FWorldBuilderFilmItem Second = Split(Mission, First, Cut);
	if (not TestTrue(TEXT("The blade makes a second shot"), GetIsValid(Mission, Second)))
	{
		return false;
	}
	TestEqual(TEXT("The caption remains before the cut"), Mission.Shots[First.Index].Caption, Before[First.Index].Caption);
	TestTrue(TEXT("The caption does not appear twice"), Mission.Shots[Second.Index].Caption.IsEmpty());
	CheckFilmViews(*this, Before, Mission.Shots, 0.f, 0.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderTimelineShotSplitTwiceTest, "RTS.WorldBuilder.TimelineShotSplitTwice",
	WorldBuilderFilmTimelineTestsPrivate::Flags)

bool FWorldBuilderTimelineShotSplitTwiceTest::RunTest(const FString&)
{
	using namespace WorldBuilderFilmTimeline;
	using namespace WorldBuilderFilmTimelineTestsPrivate;
	FWorldBuilderMission Mission = MakeMovingFilm();
	const TArray<FWorldBuilderShot> Before = Mission.Shots;
	const FWorldBuilderFilmItem Tail = Split(Mission, FWorldBuilderFilmItem(EKind::Shot, 1), 6.f);
	const FWorldBuilderFilmItem Last = Split(Mission, Tail, 8.f);
	if (not TestTrue(TEXT("A piece from the blade can be split again"), GetIsValid(Mission, Last)))
	{
		return false;
	}
	CheckFilmViews(*this, Before, Mission.Shots, 0.f, 0.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderTimelineShotSplitInBlendTest, "RTS.WorldBuilder.TimelineShotSplitInBlend",
	WorldBuilderFilmTimelineTestsPrivate::Flags)

bool FWorldBuilderTimelineShotSplitInBlendTest::RunTest(const FString&)
{
	using namespace WorldBuilderFilmTimeline;
	using namespace WorldBuilderFilmTimelineTestsPrivate;
	constexpr float ShotStart = 2.f;
	constexpr float Cut = 3.f;
	constexpr float BlendEnd = 5.f;
	constexpr float JustBefore = 0.0001f;
	FWorldBuilderMission Mission = MakeMovingFilm();
	const TArray<FWorldBuilderShot> Before = Mission.Shots;
	const FWorldBuilderFilmItem Tail = Split(Mission, FWorldBuilderFilmItem(EKind::Shot, 1), Cut);
	if (not TestTrue(TEXT("The blade can cut even while the camera blends"), Tail.GetIsSet()))
	{
		return false;
	}
	const FWorldBuilderView Camera;
	TestTrue(TEXT("There is no jump at the cut"),
		AreViewsNear(WorldBuilderShots::GetViewAt(Mission.Shots, Camera, Cut - JustBefore),
		             WorldBuilderShots::GetViewAt(Mission.Shots, Camera, Cut)));
	CheckFilmViews(*this, Before, Mission.Shots, ShotStart, BlendEnd);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderTimelineShortShotBlendTest, "RTS.WorldBuilder.TimelineShortShotBlend",
	WorldBuilderFilmTimelineTestsPrivate::Flags)

bool FWorldBuilderTimelineShortShotBlendTest::RunTest(const FString&)
{
	using namespace WorldBuilderFilmTimelineTestsPrivate;
	FWorldBuilderShot Short = MakeShot(WorldBuilderShotLimits::MinSeconds);
	Short.From.Focus = FVector2D(1000.0, 0.0);
	Short.To.Focus = FVector2D(2000.0, 0.0);
	Short.WayEnd = 0.5f;
	Short.BlendSeconds = WorldBuilderShotLimits::MaxBlendSeconds;
	const FWorldBuilderView Camera;
	const TArray<FWorldBuilderShot> Shots = {Short, MakeShot(2.f)};
	const FVector2D Expected(1500.0, 0.0);
	constexpr float JustBefore = 0.00001f;
	TestTrue(TEXT("The short shot reaches its own end even with a long blend"),
		WorldBuilderShots::GetViewAt(Shots, Camera, Short.Seconds - JustBefore).Focus.Equals(Expected, PositionTolerance));
	TestTrue(TEXT("The next shot blends from the view that was on screen"),
		WorldBuilderShots::GetViewAt(Shots, Camera, Short.Seconds).Focus.Equals(Expected, PositionTolerance));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderTimelineSoundSplitTest, "RTS.WorldBuilder.TimelineSoundSplit",
	WorldBuilderFilmTimelineTestsPrivate::Flags)

bool FWorldBuilderTimelineSoundSplitTest::RunTest(const FString&)
{
	using namespace WorldBuilderFilmTimeline;
	using namespace WorldBuilderFilmTimelineTestsPrivate;
	FWorldBuilderMission Mission;
	const FWorldBuilderFilmClip Sound = MakeSound();
	const FWorldBuilderFilmItem First = AddClip(Mission, Sound);
	constexpr float Cut = 7.f;
	const FWorldBuilderFilmItem Second = Split(Mission, First, Cut);
	if (not TestTrue(TEXT("The voice can be split"), GetIsValid(Mission, Second)))
	{
		return false;
	}
	const FWorldBuilderFilmClip& Left = Mission.FilmClips[First.Index];
	const FWorldBuilderFilmClip& Right = Mission.FilmClips[Second.Index];
	TestEqual(TEXT("The halves meet at the cut"), Left.GetEnd(), Right.Start);
	TestEqual(TEXT("The voice still ends at the same time"), Right.GetEnd(), Sound.GetEnd());
	TestEqual(TEXT("The second half picks up where the first half stopped"), Right.SoundOffset, 5.f);
	TestEqual(TEXT("The first half keeps the entrance fade"), Left.FadeIn, Sound.FadeIn);
	TestEqual(TEXT("The second half keeps the exit fade"), Right.FadeOut, Sound.FadeOut);
	TestEqual(TEXT("The voice plays at full volume at the cut"), WorldBuilderFilmClips::GetLoudness(Mission.FilmClips, Second.Index, Cut), 1.f);
	TestEqual(TEXT("There is no dip just before the cut"),
		WorldBuilderFilmClips::GetLoudness(Mission.FilmClips, First.Index, Cut - SampleStep), 1.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderTimelineLightSplitTest, "RTS.WorldBuilder.TimelineLightSplit",
	WorldBuilderFilmTimelineTestsPrivate::Flags)

bool FWorldBuilderTimelineLightSplitTest::RunTest(const FString&)
{
	using namespace WorldBuilderFilmTimeline;
	using namespace WorldBuilderFilmTimelineTestsPrivate;
	FWorldBuilderMission Mission;
	constexpr float Cut = 4.f;
	FWorldBuilderFilmClip Light;
	Light.Track = EWorldBuilderFilmTrack::World;
	Light.Effect = EWorldBuilderFilmEffect::Light;
	Light.Start = 1.f;
	Light.Seconds = 6.f;
	Light.SunBrightness = 2.f;
	const FWorldBuilderFilmItem Sun = AddClip(Mission, Light);
	Light.Effect = EWorldBuilderFilmEffect::Fog;
	Light.FogDensity = 3.f;
	const FWorldBuilderFilmItem Fog = AddClip(Mission, Light);
	const TArray<FWorldBuilderFilmClip> Original = Mission.FilmClips;
	TestFalse(TEXT("The blade leaves the light transition intact"), Split(Mission, Sun, Cut).GetIsSet());
	TestFalse(TEXT("The blade leaves the fog transition intact"), Split(Mission, Fog, Cut).GetIsSet());
	const FWorldBuilderLighting Before;
	constexpr float AfterEnd = 9.f;
	for (float Seconds = 0.f; Seconds <= AfterEnd; Seconds += SampleStep)
	{
		TestTrue(FString::Printf(TEXT("The blade leaves the light and fog the same at %.3f seconds"), Seconds),
			WorldBuilderFilmClips::GetLightAt(Mission.FilmClips, Before, Seconds)
				== WorldBuilderFilmClips::GetLightAt(Original, Before, Seconds));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderTimelineSoundTrimTest, "RTS.WorldBuilder.TimelineSoundTrim",
	WorldBuilderFilmTimelineTestsPrivate::Flags)

bool FWorldBuilderTimelineSoundTrimTest::RunTest(const FString&)
{
	using namespace WorldBuilderFilmTimeline;
	using namespace WorldBuilderFilmTimelineTestsPrivate;
	FWorldBuilderMission Mission;
	const FWorldBuilderFilmClip Sound = MakeSound();
	const FWorldBuilderFilmItem Item = AddClip(Mission, Sound);
	constexpr float SoundSeconds = 9.f;
	Trim(Mission, Item, EGrip::StartEdge, 1.f, SoundSeconds);
	TestEqual(TEXT("The clip cannot begin before the recording"), GetStart(Mission, Item), 2.f);
	TestEqual(TEXT("Pulling the start keeps the other edge fixed"), Mission.FilmClips[Item.Index].GetEnd(), Sound.GetEnd());
	Trim(Mission, Item, EGrip::StartEdge, 7.f, SoundSeconds);
	TestEqual(TEXT("Trimming the start skips that part of the recording"), Mission.FilmClips[Item.Index].SoundOffset, 5.f);
	Trim(Mission, Item, EGrip::EndEdge, 15.f, SoundSeconds);
	TestEqual(TEXT("The clip cannot extend past the recording"), Mission.FilmClips[Item.Index].GetEnd(), 11.f);
	Trim(Mission, Item, EGrip::EndEdge, 8.f, SoundSeconds);
	const FWorldBuilderFilmClip& Short = Mission.FilmClips[Item.Index];
	TestTrue(TEXT("The shortened fades fit the sound"), FMath::IsNearlyEqual(Short.FadeIn + Short.FadeOut, Short.Seconds));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderTimelineShotTrimTest, "RTS.WorldBuilder.TimelineShotTrim",
	WorldBuilderFilmTimelineTestsPrivate::Flags)

bool FWorldBuilderTimelineShotTrimTest::RunTest(const FString&)
{
	using namespace WorldBuilderFilmTimeline;
	using namespace WorldBuilderFilmTimelineTestsPrivate;
	FWorldBuilderMission Mission = MakeMovingFilm();
	const FWorldBuilderFilmItem Shot(EKind::Shot, 1);
	const FWorldBuilderFilmItem Following(EKind::Shot, 2);
	FWorldBuilderShot Expected = Mission.Shots[Shot.Index];
	Trim(Mission, Shot, EGrip::StartEdge, 6.f, 0.f);
	Expected.Seconds = 4.f;
	TestTrue(TEXT("Pulling the left edge only shortens the shot"), Mission.Shots[Shot.Index] == Expected);
	TestEqual(TEXT("The following shot moves up to meet it"), GetStart(Mission, Following), 6.f);
	Trim(Mission, Shot, EGrip::EndEdge, 2.f, 0.f);
	Expected.Seconds = WorldBuilderShotLimits::MinSeconds;
	TestTrue(TEXT("The camera never loses this shot entirely"), Mission.Shots[Shot.Index] == Expected);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderTimelineCapacityTest, "RTS.WorldBuilder.TimelineCapacity",
	WorldBuilderFilmTimelineTestsPrivate::Flags)

bool FWorldBuilderTimelineCapacityTest::RunTest(const FString&)
{
	using namespace WorldBuilderFilmTimeline;
	using namespace WorldBuilderFilmTimelineTestsPrivate;
	FWorldBuilderMission Mission;
	Mission.Shots.SetNum(WorldBuilderShotLimits::MaxShots);
	Mission.FilmClips.SetNum(WorldBuilderFilmLimits::MaxClips);
	Mission.FilmMarkers.SetNum(WorldBuilderFilmLimits::MaxMarkers);
	const FWorldBuilderFilmItem Shot(EKind::Shot, 0);
	const FWorldBuilderFilmItem Clip(EKind::Clip, 0);
	TestFalse(TEXT("A full map has no more room for camera shots"), AddShot(Mission, MakeShot(2.f), 0).GetIsSet());
	TestFalse(TEXT("A full map has no more room for flags"), AddMarker(Mission, FWorldBuilderFilmMarker()).GetIsSet());
	TestFalse(TEXT("A full map has no more room for pieces"), AddClip(Mission, FWorldBuilderFilmClip()).GetIsSet());
	TestFalse(TEXT("The blade respects the shot limit"), Split(Mission, Shot, 2.f).GetIsSet());
	TestFalse(TEXT("The blade respects the clip limit"), Split(Mission, Clip, 2.f).GetIsSet());
	TestEqual(TEXT("A failed cut keeps the full camera shot"), GetSeconds(Mission, Shot), FWorldBuilderShot().Seconds);
	TestEqual(TEXT("A failed cut keeps the full clip"), GetSeconds(Mission, Clip), FWorldBuilderFilmClip().Seconds);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderTimelineMinimumCutTest, "RTS.WorldBuilder.TimelineMinimumCut",
	WorldBuilderFilmTimelineTestsPrivate::Flags)

bool FWorldBuilderTimelineMinimumCutTest::RunTest(const FString&)
{
	using namespace WorldBuilderFilmTimeline;
	using namespace WorldBuilderFilmTimelineTestsPrivate;
	constexpr float Length = 2.f;
	using namespace WorldBuilderShotLimits;
	FWorldBuilderMission Mission;
	const FWorldBuilderFilmItem Shot = AddShot(Mission, MakeShot(Length), 0);
	TestFalse(TEXT("The blade cannot leave a sliver at the start"), Split(Mission, Shot, MinSeconds * 0.5f).GetIsSet());
	TestFalse(TEXT("The blade cannot leave a sliver at the end"), Split(Mission, Shot, Length - MinSeconds * 0.5f).GetIsSet());
	TestTrue(TEXT("A half exactly at the minimum is still allowed"), Split(Mission, Shot, MinSeconds).GetIsSet());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderTimelineMinimumPathTest, "RTS.WorldBuilder.TimelineMinimumPath",
	WorldBuilderFilmTimelineTestsPrivate::Flags)

bool FWorldBuilderTimelineMinimumPathTest::RunTest(const FString&)
{
	using namespace WorldBuilderFilmTimeline;
	using namespace WorldBuilderFilmTimelineTestsPrivate;
	FWorldBuilderMission Mission;
	FWorldBuilderShot ShortPath = MakeShot(4.f);
	ShortPath.WayEnd = WorldBuilderShotLimits::MinWayPart;
	ShortPath.To.Focus = FVector2D(9000.0, 0.0);
	const FWorldBuilderFilmItem Shot = AddShot(Mission, ShortPath, 0);
	TestFalse(TEXT("The blade cannot make a camera path that the map file would reset"), Split(Mission, Shot, 2.f).GetIsSet());
	TestTrue(TEXT("The original camera path stays intact"), Mission.Shots.Num() == 1 && Mission.Shots[0] == ShortPath);
	return true;
}

#endif
