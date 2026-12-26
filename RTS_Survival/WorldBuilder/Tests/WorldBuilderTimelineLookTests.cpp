// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include <limits>

#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderTimelineView.h"
#include "RTS_Survival/WorldBuilder/UI/WorldBuilderTimeline.h"
#include "RTS_Survival/WorldBuilder/UI/WorldBuilderTimelineLook.h"

namespace WorldBuilderTimelineLookTestsPrivate
{
	using namespace WorldBuilderTimelineLook;

	const FLayout Layout(FVector2D(1870.0, 360.0), UWorldBuilderTimeline::NamesWidth);
	constexpr float FilmSeconds = 40.f;
	constexpr float ViewStart = 10.f;
	constexpr float ViewEnd = 20.f;
	constexpr float LongFilm = 3600.f;
	constexpr double PieceWidth = 160.0;
	constexpr double ShortWidth = 12.0;
	constexpr double NearEdge = 2.0;
	constexpr double ShortBody = 5.0;
	constexpr int32 TwoLanes = 2;
	constexpr int32 UpperLane = 0;
	constexpr int32 LowerLane = 1;
	constexpr double NaN = std::numeric_limits<double>::quiet_NaN();
	constexpr double Infinity = std::numeric_limits<double>::infinity();
	const FWorldBuilderFilmItem First{EWorldBuilderFilmItem::Clip, 0};
	const FWorldBuilderFilmItem Second{EWorldBuilderFilmItem::Clip, 1};

	void TestGaps(FAutomationTestBase& Test, const FLayout& Tested, const double Pixel)
	{
		const auto TestIsWhole = [&Test, Pixel](const TCHAR* const What, const double Value)
		{
			Test.TestTrue(What, FMath::IsNearlyEqual(Value / Pixel, FMath::RoundToDouble(Value / Pixel), UE_KINDA_SMALL_NUMBER));
		};
		double Above = Tested.Ruler().Max.Y;
		for (int32 Row = CameraRow; Row < RowCount; ++Row)
		{
			const FBox2D Bounds = Tested.Row(Row);
			Test.TestTrue(TEXT("Every gap is as large as the others"), FMath::IsNearlyEqual(Bounds.Min.Y - Above, Tested.Gap));
			TestIsWhole(TEXT("A row begins on a pixel"), Bounds.Min.Y);
			TestIsWhole(TEXT("A row ends on a pixel"), Bounds.Max.Y);
			Above = Bounds.Max.Y;
		}
		Test.TestTrue(TEXT("So is the one over the overview"), FMath::IsNearlyEqual(Tested.Overview().Min.Y - Above, Tested.Gap));
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderTimelineLookRowsTest, "RTS.WorldBuilder.TimelineLookRows",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderTimelineLookRowsTest::RunTest(const FString&)
{
	using namespace WorldBuilderTimelineLookTestsPrivate;
	const FBox2D Camera = Layout.Row(CameraRow);
	const FBox2D Titles = Layout.Row(GetRow(EWorldBuilderFilmTrack::Title));
	const FBox2D World = Layout.Row(GetRow(EWorldBuilderFilmTrack::World));
	TestTrue(TEXT("Camera has room for a picture above the other rows"), Camera.GetSize().Y > Titles.GetSize().Y);
	TestTrue(TEXT("Every row sits between the ruler and overview"),
	         Camera.Min.Y >= Layout.Ruler().Max.Y && Camera.Max.Y <= Titles.Min.Y && World.Max.Y <= Layout.Overview().Min.Y);
	TestTrue(TEXT("World and Titles have the same room"), FMath::IsNearlyEqual(World.GetSize().Y, Titles.GetSize().Y));

	int32 LaneCounts[RowCount] = {1, 1, 1, 1, 1, 1};
	LaneCounts[GetRow(EWorldBuilderFilmTrack::Sound)] = TwoLanes;
	const FLayout Busy(FVector2D(Layout.Right, Layout.Bottom), UWorldBuilderTimeline::NamesWidth, LaneCounts);
	const FBox2D Sounds = Busy.Row(GetRow(EWorldBuilderFilmTrack::Sound));
	TestTrue(TEXT("Sounds that overlap get more room"), Sounds.GetSize().Y > Layout.Row(GetRow(EWorldBuilderFilmTrack::Sound)).GetSize().Y);
	constexpr double ReadableHeight = 13.0;
	TestTrue(TEXT("Each of them can show its name"),
	         Piece(Sounds, LowerLane, TwoLanes, Sounds.Min.X, Sounds.Max.X).GetSize().Y >= ReadableHeight);
	TestTrue(TEXT("All rows together stay as high"), FMath::IsNearlyEqual(Busy.Row(RowCount - 1).Max.Y, World.Max.Y));
	TestGaps(*this, Layout, 1.0);
	TestGaps(*this, Busy, 1.0);
	// The same layout on a 1280x720 screen.
	constexpr double LargePixel = 1.5;
	TestGaps(*this, FLayout(FVector2D(Layout.Right, Layout.Bottom), UWorldBuilderTimeline::NamesWidth, LaneCounts, LargePixel), LargePixel);
	const FHit Empty = FindHit(Layout, World.GetCenter(), {}, FBox2D(ForceInit));
	TestTrue(TEXT("An empty row is still a scrub target"), Empty.Part == EPart::Row && not Empty.Item.GetIsSet());
	TestTrue(TEXT("The row name is outside the scrub area"),
	         FindHit(Layout, FVector2D(0.0, World.GetCenter().Y), {}, FBox2D(ForceInit)).Part == EPart::None);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderTimelineFileDropRowsTest, "RTS.WorldBuilder.TimelineFileDropRows",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderTimelineFileDropRowsTest::RunTest(const FString&)
{
	using namespace WorldBuilderTimelineLookTestsPrivate;
	const EWorldBuilderFilmTrack AudioTracks[] =
	{
		EWorldBuilderFilmTrack::Voice, EWorldBuilderFilmTrack::Music, EWorldBuilderFilmTrack::Sound
	};
	for (const EWorldBuilderFilmTrack Track : AudioTracks)
	{
		const FBox2D Row = Layout.Row(GetRow(Track));
		const TOptional<EWorldBuilderFilmTrack> Hit = UWorldBuilderTimeline::FindTrackInLayout(Layout, Row.GetCenter());
		TestTrue(TEXT("Dropping on an audio row finds that row"), Hit.IsSet() && *Hit == Track);
	}
	const FBox2D Music = Layout.Row(GetRow(EWorldBuilderFilmTrack::Music));
	const FVector2D RowLabel(0.0, Music.GetCenter().Y);
	TestFalse(TEXT("The row label does not place a piece"), UWorldBuilderTimeline::FindTrackInLayout(Layout, RowLabel).IsSet());
	TestFalse(TEXT("The camera row cannot set the sound track"),
		UWorldBuilderTimeline::FindTrackInLayout(Layout, Layout.Row(CameraRow).GetCenter()).IsSet());
	TestFalse(TEXT("Dragging outside the time area gives no row"),
		UWorldBuilderTimeline::FindTrackInLayout(Layout, Layout.Overview().GetCenter()).IsSet());
	TestFalse(TEXT("An invalid screen position gives no row"),
		UWorldBuilderTimeline::FindTrackInLayout(Layout, FVector2D(NaN, Infinity)).IsSet());
	const FLayout Collapsed(FVector2D::ZeroVector, UWorldBuilderTimeline::NamesWidth);
	TestFalse(TEXT("A collapsed timeline has no row for a drop"),
		UWorldBuilderTimeline::FindTrackInLayout(Collapsed, FVector2D::ZeroVector).IsSet());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderTimelineLookLanesTest, "RTS.WorldBuilder.TimelineLookLanes",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderTimelineLookLanesTest::RunTest(const FString&)
{
	using namespace WorldBuilderTimelineLookTestsPrivate;
	const int32 Row = GetRow(EWorldBuilderFilmTrack::Sound);
	const FBox2D Track = Layout.Row(Row);
	const double Start = Track.Min.X + PieceWidth;
	const double End = Start + PieceWidth;
	const FBox2D Upper = Piece(Track, UpperLane, TwoLanes, Start, End);
	const FBox2D Lower = Piece(Track, LowerLane, TwoLanes, Start, End);
	const TArray<FPiece> Pieces = {{First, Upper, Row}, {Second, Lower, Row}};
	TestTrue(TEXT("Overlapping sounds can each be chosen"),
	         FindHit(Layout, Upper.GetCenter(), Pieces, FBox2D(ForceInit)).Item == First &&
	         FindHit(Layout, Lower.GetCenter(), Pieces, FBox2D(ForceInit)).Item == Second);
	TestTrue(TEXT("Both lanes fit inside their row"), Upper.Min.Y >= Track.Min.Y && Lower.Max.Y <= Track.Max.Y);
	TestTrue(TEXT("The lower lane starts a full lane below the upper one"),
	         FMath::IsNearlyEqual(Lower.Min.Y - Upper.Min.Y, Layout.LaneHeight(Row, TwoLanes)));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderTimelineLookTrimTest, "RTS.WorldBuilder.TimelineLookTrim",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderTimelineLookTrimTest::RunTest(const FString&)
{
	using namespace WorldBuilderTimelineLookTestsPrivate;
	const int32 Row = GetRow(EWorldBuilderFilmTrack::Music);
	const FBox2D Track = Layout.Row(Row);
	const double Start = Track.Min.X + PieceWidth;
	const FBox2D Short = Piece(Track, UpperLane, 1, Start, Start + ShortWidth);
	const TArray<FPiece> Pieces = {{First, Short, Row}};
	const double Y = Short.GetCenter().Y;
	const FBox2D None(ForceInit);
	TestTrue(TEXT("The left edge trims the start"),
	         FindHit(Layout, FVector2D(Short.Min.X + NearEdge, Y), Pieces, None).Grip == EWorldBuilderFilmGrip::StartEdge);
	TestTrue(TEXT("The right edge trims the end"),
	         FindHit(Layout, FVector2D(Short.Max.X - NearEdge, Y), Pieces, None).Grip == EWorldBuilderFilmGrip::EndEdge);
	TestTrue(TEXT("A short clip still has a handle for moving it"),
	         FindHit(Layout, FVector2D(Short.Min.X + ShortBody, Y), Pieces, None).Grip == EWorldBuilderFilmGrip::Body);
	const FBox2D Scrolled = Piece(Track, UpperLane, 1, Track.Min.X - PieceWidth, Track.Min.X + PieceWidth);
	const TArray<FPiece> ScrolledPieces = {{First, Scrolled, Row}};
	const FHit AtWindow = FindHit(Layout, FVector2D(Track.Min.X + NearEdge, Y), ScrolledPieces, None);
	TestTrue(TEXT("A window edge cannot trim the middle of a clip"), AtWindow.Item == First && AtWindow.Grip == EWorldBuilderFilmGrip::Body);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderTimelineLookFlagsTest, "RTS.WorldBuilder.TimelineLookFlags",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderTimelineLookFlagsTest::RunTest(const FString&)
{
	using namespace WorldBuilderTimelineLookTestsPrivate;
	const FWorldBuilderFilmItem Front{EWorldBuilderFilmItem::Marker, 1};
	const FWorldBuilderFilmItem Back{EWorldBuilderFilmItem::Marker, 0};
	const FBox2D Flag = Marker(Layout, Layout.Left + PieceWidth, PieceWidth);
	const TArray<FPiece> Pieces = {{Back, Flag, INDEX_NONE}, {Front, Flag, INDEX_NONE}};
	const FBox2D None(ForceInit);
	const FHit Hit = FindHit(Layout, Flag.GetCenter(), Pieces, None);
	TestTrue(TEXT("Clicking the note chooses its visible flag"), Hit.Item == Front && Hit.Part == EPart::Marker);
	const FVector2D BelowNote(Flag.GetCenter().X, Layout.RulerBottom - NearEdge);
	TestTrue(TEXT("Below the note the ruler still scrubs"), FindHit(Layout, BelowNote, Pieces, None).Part == EPart::Ruler);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderTimelineLookOverviewTest, "RTS.WorldBuilder.TimelineLookOverview",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderTimelineLookOverviewTest::RunTest(const FString&)
{
	using namespace WorldBuilderTimelineLookTestsPrivate;
	const FBox2D Window = OverviewWindow(Layout, FilmSeconds, ViewStart, ViewEnd);
	const double Y = Window.GetCenter().Y;
	TestTrue(TEXT("The window can be dragged"), FindHit(Layout, Window.GetCenter(), {}, Window).Part == EPart::OverviewWindow);
	TestTrue(TEXT("The left edge can be grabbed from just outside the window"),
	         FindHit(Layout, FVector2D(Window.Min.X - NearEdge, Y), {}, Window).Part == EPart::OverviewStart);
	TestTrue(TEXT("The right edge can be grabbed from inside the window"),
	         FindHit(Layout, FVector2D(Window.Max.X - NearEdge, Y), {}, Window).Part == EPart::OverviewEnd);
	TestEqual(TEXT("The overview's left window edge maps back to the first visible time"),
	          OverviewSeconds(Layout, FilmSeconds, Window.Min.X), ViewStart);
	TestEqual(TEXT("The overview's right end cannot scroll past its duration"),
	          OverviewSeconds(Layout, FilmSeconds, Layout.Right + PieceWidth), FilmSeconds);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderTimelineLookZoomGripTest, "RTS.WorldBuilder.TimelineLookZoomGrip",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderTimelineLookZoomGripTest::RunTest(const FString&)
{
	using namespace WorldBuilderTimelineLookTestsPrivate;
	const float End = ViewStart + FWorldBuilderTimelineView::MinSecondsWide;
	const FBox2D Window = OverviewWindow(Layout, LongFilm, ViewStart, End);
	const double Y = Window.GetCenter().Y;
	TestTrue(TEXT("At maximum zoom the overview still offers a scroll handle"),
	         FindHit(Layout, Window.GetCenter(), {}, Window).Part == EPart::OverviewWindow);
	TestTrue(TEXT("The zoomed window still has a separate right edge"),
	         FindHit(Layout, FVector2D(Window.Max.X - NearEdge, Y), {}, Window).Part == EPart::OverviewEnd);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderTimelineLookLimitsTest, "RTS.WorldBuilder.TimelineLookLimits",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderTimelineLookLimitsTest::RunTest(const FString&)
{
	using namespace WorldBuilderTimelineLookTestsPrivate;
	const FBox2D Camera = Layout.Row(CameraRow);
	const FBox2D None(ForceInit);
	TestFalse(TEXT("An unknown row has no target"), Layout.Row(RowCount).bIsValid);
	TestFalse(TEXT("An unknown lane has no target"), Piece(Camera, TwoLanes, TwoLanes, Camera.Min.X, Camera.Max.X).bIsValid);
	TestFalse(TEXT("A reversed time range has no target"), Piece(Camera, UpperLane, TwoLanes, Camera.Max.X, Camera.Min.X).bIsValid);
	TestFalse(TEXT("A piece with an unknown start has no target"), Piece(Camera, UpperLane, TwoLanes, NaN, Camera.Max.X).bIsValid);
	TestFalse(TEXT("An infinite piece has no target"), Piece(Camera, UpperLane, TwoLanes, Camera.Min.X, Infinity).bIsValid);
	TestTrue(TEXT("An infinite pointer coordinate hits nothing"),
	         FindHit(Layout, FVector2D(Infinity, Camera.GetCenter().Y), {}, None).Part == EPart::None);
	const FLayout Collapsed(FVector2D(0.0, 0.0), UWorldBuilderTimeline::NamesWidth);
	TestTrue(TEXT("A collapsed timeline has no target"), FindHit(Collapsed, FVector2D::ZeroVector, {}, None).Part == EPart::None);
	const TArray<FPiece> Stale = {{{EWorldBuilderFilmItem::Shot, INDEX_NONE}, Camera, CameraRow}};
	TestTrue(TEXT("A piece without an index leaves the row free to scrub"),
	         FindHit(Layout, Camera.GetCenter(), Stale, None).Part == EPart::Row);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderTimelineLookWaveTest, "RTS.WorldBuilder.TimelineLookWave",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderTimelineLookWaveTest::RunTest(const FString&)
{
	using namespace WorldBuilderTimelineLookTestsPrivate;
	constexpr uint8 Quiet = 64;
	constexpr uint8 Loud = 255;
	const TArray<uint8> Peaks = {Quiet, Loud};
	constexpr float Duration = 4.f;
	constexpr float Offset = 3.f;
	constexpr float HalfVolume = 0.5f;
	TestEqual(TEXT("A trim can reveal a later, louder peak"), WavePeak(Peaks, Duration, Offset, 1.f, false), 1.f);
	TestEqual(TEXT("The shape reflects the chosen volume"), WavePeak(Peaks, Duration, Offset, HalfVolume, false), HalfVolume);
	TestEqual(TEXT("A loop repeats the same portion"), WavePeak(Peaks, Duration, Duration + Offset, 1.f, true), 1.f);
	TestEqual(TEXT("A one-shot has no wave after it ends"), WavePeak(Peaks, Duration, Duration + Offset, 1.f, false), 0.f);
	TestEqual(TEXT("An empty peak list has no wave"), WavePeak({}, Duration, Offset, 1.f, false), 0.f);
	TestEqual(TEXT("A bad sound length has no wave"), WavePeak(Peaks, static_cast<float>(NaN), Offset, 1.f, true), 0.f);
	TestEqual(TEXT("An infinite source offset has no wave"), WavePeak(Peaks, Duration, static_cast<float>(Infinity), 1.f, true), 0.f);
	return true;
}

#endif
