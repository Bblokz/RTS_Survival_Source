// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include <limits>

#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderTimelineView.h"

namespace WorldBuilderTimelineViewTestsPrivate
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr float NaN = std::numeric_limits<float>::quiet_NaN();
	constexpr float Infinity = std::numeric_limits<float>::infinity();
	constexpr float Tolerance = 0.001f;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderTimelineViewScaleTest, "RTS.WorldBuilder.TimelineViewScale",
	WorldBuilderTimelineViewTestsPrivate::Flags)

bool FWorldBuilderTimelineViewScaleTest::RunTest(const FString&)
{
	FWorldBuilderTimelineView View;
	View.SetStart(7.f);
	View.SetWidth(600.f);
	TestEqual(TEXT("The visible start is at the left of the timeline"), View.ToPixels(View.GetStart()), 0.f);
	TestEqual(TEXT("The visible end is at the right of the timeline"), View.ToPixels(View.GetEnd()), View.GetWidth());
	constexpr float Picked = 17.f;
	TestEqual(TEXT("Picking a point on screen finds the same time"), View.ToSeconds(View.ToPixels(Picked)), Picked);
	TestEqual(TEXT("The same screen distance measures the same time while scrolled"), View.GetSecondsFor(100.f), 5.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderTimelineViewZoomAnchorTest, "RTS.WorldBuilder.TimelineViewZoomAnchor",
	WorldBuilderTimelineViewTestsPrivate::Flags)

bool FWorldBuilderTimelineViewZoomAnchorTest::RunTest(const FString&)
{
	using namespace WorldBuilderTimelineViewTestsPrivate;
	FWorldBuilderTimelineView View;
	View.SetStart(10.f);
	constexpr float Anchor = 20.f;
	const float Pixels = View.ToPixels(Anchor);
	View.Zoom(2.f, Anchor);
	TestTrue(TEXT("Zooming in keeps the cursor above the same event"), FMath::IsNearlyEqual(View.ToPixels(Anchor), Pixels, Tolerance));
	View.SetZoomShare(0.7f, Anchor);
	TestTrue(TEXT("Using the slider also keeps the event in place"), FMath::IsNearlyEqual(View.ToPixels(Anchor), Pixels, Tolerance));
	TestEqual(TEXT("The zoom slider follows the visible window"), View.GetZoomShare(), 0.7f, Tolerance);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderTimelineViewZoomLimitTest, "RTS.WorldBuilder.TimelineViewZoomLimit",
	WorldBuilderTimelineViewTestsPrivate::Flags)

bool FWorldBuilderTimelineViewZoomLimitTest::RunTest(const FString&)
{
	using namespace WorldBuilderTimelineViewTestsPrivate;
	FWorldBuilderTimelineView View;
	View.ShowAll(0.f);
	TestEqual(TEXT("Even with no film, the ruler has a usable span"), View.GetSecondsWide(), View.MinSecondsWide);
	View.SetZoomShare(-1.f, 0.f);
	TestEqual(TEXT("Zooming out stops at the longest span"), View.GetSecondsWide(), View.MaxSecondsWide, Tolerance);
	View.SetZoomShare(2.f, 0.f);
	TestEqual(TEXT("Zooming in stops at the shortest span"), View.GetSecondsWide(), View.MinSecondsWide, Tolerance);
	View.Scroll(-20.f);
	TestEqual(TEXT("Scrolling cannot show time before the film"), View.GetStart(), 0.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderTimelineViewRevealTest, "RTS.WorldBuilder.TimelineViewReveal",
	WorldBuilderTimelineViewTestsPrivate::Flags)

bool FWorldBuilderTimelineViewRevealTest::RunTest(const FString&)
{
	FWorldBuilderTimelineView View;
	View.ShowAll(20.f);
	TestTrue(TEXT("Fitting a film leaves some room behind it"), View.GetEnd() > 20.f);
	constexpr float Far = 35.f;
	View.Reveal(Far);
	TestTrue(TEXT("A later edge comes onto the screen with a margin"), View.GetStart() < Far && View.GetEnd() > Far);
	const float Start = View.GetStart();
	View.Reveal(View.ToSeconds(View.GetWidth() * 0.5f));
	TestEqual(TEXT("A time already in view does not scroll the ruler"), View.GetStart(), Start);
	View.Reveal(0.f);
	TestEqual(TEXT("Returning to the intro brings the start back"), View.GetStart(), 0.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderTimelineViewInvalidInputsTest, "RTS.WorldBuilder.TimelineViewInvalidInputs",
	WorldBuilderTimelineViewTestsPrivate::Flags)

bool FWorldBuilderTimelineViewInvalidInputsTest::RunTest(const FString&)
{
	using namespace WorldBuilderTimelineViewTestsPrivate;
	FWorldBuilderTimelineView View;
	View.SetStart(3.f);
	const float Before = View.GetSecondsWide();
	View.SetWidth(0.f);
	View.SetWidth(Infinity);
	View.SetStart(NaN);
	View.ShowAll(Infinity);
	View.Zoom(Infinity, 0.f);
	View.SetZoomShare(NaN, 0.f);
	View.Reveal(NaN);
	TestEqual(TEXT("A collapsed row still has usable coordinates"), View.ToSeconds(View.ToPixels(8.f)), 8.f, Tolerance);
	TestEqual(TEXT("A bad input leaves the current zoom intact"), View.GetSecondsWide(), Before);
	TestEqual(TEXT("A bad cursor position does not move the ruler"), View.GetStart(), 3.f);
	TestTrue(TEXT("A bad time cannot produce an infinite screen position"), FMath::IsFinite(View.ToPixels(Infinity)));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderTimelineViewRulerTest, "RTS.WorldBuilder.TimelineViewRuler",
	WorldBuilderTimelineViewTestsPrivate::Flags)

bool FWorldBuilderTimelineViewRulerTest::RunTest(const FString&)
{
	FWorldBuilderTimelineView View;
	View.SetWidth(300.f);
	TestEqual(TEXT("Labels on the ruler have enough space"), View.GetRulerStep(49.f), 5.f);
	TestEqual(TEXT("A minute divides into quarters"), FWorldBuilderTimelineView::GetRulerParts(60.f), 4);
	TestEqual(TEXT("Thirty seconds divides into ten-second ticks"), FWorldBuilderTimelineView::GetRulerParts(30.f), 3);
	TestEqual(TEXT("A decimal display carries into the next minute"), FWorldBuilderTimelineView::GetTimeText(59.98f, true),
		FString(TEXT("1:00.0")));
	TestEqual(TEXT("Whole-second labels omit tenths"), FWorldBuilderTimelineView::GetTimeText(65.f, false), FString(TEXT("1:05")));
	return true;
}

#endif
