// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include <limits>

#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderHistory.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderMissionEditor.h"

namespace WorldBuilderFilmEditorTestsPrivate
{
	using EKind = EWorldBuilderFilmItem;
	using EGrip = EWorldBuilderFilmGrip;

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr float NaN = std::numeric_limits<float>::quiet_NaN();
	constexpr float Infinity = std::numeric_limits<float>::infinity();

	FWorldBuilderShot MakeShot(const TCHAR* const Caption, const int32 Film = 0)
	{
		FWorldBuilderShot Shot;
		Shot.Flight = Film;
		Shot.Caption = Caption;
		return Shot;
	}

	FWorldBuilderFilmClip MakeSound()
	{
		FWorldBuilderFilmClip Clip;
		Clip.Track = EWorldBuilderFilmTrack::Voice;
		Clip.SoundId = TEXT("Radio");
		Clip.Start = 4.f;
		Clip.Seconds = 6.f;
		Clip.FadeIn = 2.f;
		Clip.FadeOut = 2.f;
		return Clip;
	}

	struct FBench
	{
		explicit FBench(const FWorldBuilderMission& Mission = FWorldBuilderMission())
			: Map(FWorldBuilderDocument::MakeNew(TEXT("Cutting Room"), TEXT("Test"), WorldBuilderLimits::SmallMapComponents))
		{
			Map->Header.Type = EWorldBuilderMapType::Mission;
			Map->Mission = Mission;
			const UWorldBuilderCatalog& Catalog = *NewObject<UWorldBuilderCatalog>(GetTransientPackage());
			Editor.Begin(*Map, Catalog, [this](FWorldBuilderEdit&& Edit)
			{
				History.Add(MoveTemp(Edit));
			});
		}

		FWorldBuilderFilmEditor& Films()
		{
			return Editor.GetFilms();
		}

		void Undo()
		{
			History.Undo(*Map, Map->Terrain);
			Editor.CheckSelection();
		}

		void Redo()
		{
			History.Redo(*Map, Map->Terrain);
			Editor.CheckSelection();
		}

		TSharedRef<FWorldBuilderDocument> Map;
		FWorldBuilderHistory History;
		FWorldBuilderMissionEditor Editor;
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderFilmEditorSelectionTest, "RTS.WorldBuilder.FilmEditorSelection",
	WorldBuilderFilmEditorTestsPrivate::Flags)

bool FWorldBuilderFilmEditorSelectionTest::RunTest(const FString&)
{
	using namespace WorldBuilderFilmEditorTestsPrivate;
	FWorldBuilderMission Mission;
	Mission.Shots = {MakeShot(TEXT("Intro")), MakeShot(TEXT("Valley"), 1), MakeShot(TEXT("River"), 1)};
	FBench Bench(Mission);
	FWorldBuilderFilmEditor& Film = Bench.Films();
	Film.OpenFilm(1);
	const FWorldBuilderFilmItem River(EKind::Shot, 2);
	Film.Select(River);
	TestEqual(TEXT("The timeline selection is also chosen on the map"), Bench.Editor.GetSelectedShot(), River.Index);
	Bench.Editor.SelectShot(1);
	TestTrue(TEXT("A map click immediately replaces the timeline choice"), Film.GetSelected() == FWorldBuilderFilmItem(EKind::Shot, 1));
	Bench.Editor.OpenFilm(0);
	TestEqual(TEXT("Opening a film elsewhere also opens it in the timeline"), Film.GetFilm(), 0);
	TestFalse(TEXT("The shot from the closed film is let go"), Film.GetSelected().GetIsSet());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderFilmEditorDeleteShotTest, "RTS.WorldBuilder.FilmEditorDeleteShot",
	WorldBuilderFilmEditorTestsPrivate::Flags)

bool FWorldBuilderFilmEditorDeleteShotTest::RunTest(const FString&)
{
	using namespace WorldBuilderFilmEditorTestsPrivate;
	FWorldBuilderMission Mission;
	Mission.Shots = {MakeShot(TEXT("Road")), MakeShot(TEXT("Other"), 1), MakeShot(TEXT("River"))};
	FBench Bench(Mission);
	FWorldBuilderFilmEditor& Film = Bench.Films();
	Film.Select(FWorldBuilderFilmItem(EKind::Shot, 0));
	Film.DeleteSelected();
	TestEqual(TEXT("Deleting selects the next shot in this film"), Bench.Editor.GetSelectedShot(), 1);
	TestTrue(TEXT("The timeline follows the replacement choice"), Film.GetSelected() == FWorldBuilderFilmItem(EKind::Shot, 1));
	Bench.Undo();
	TestTrue(TEXT("Undo restores the camera lineup"), Bench.Map->Mission.Shots == Mission.Shots);
	Bench.Redo();
	TestEqual(TEXT("Redo selects a shot in the open film"), Bench.Editor.GetSelectedShot(), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderFilmEditorEmptyDeleteTest, "RTS.WorldBuilder.FilmEditorEmptyDelete",
	WorldBuilderFilmEditorTestsPrivate::Flags)

bool FWorldBuilderFilmEditorEmptyDeleteTest::RunTest(const FString&)
{
	using namespace WorldBuilderFilmEditorTestsPrivate;
	FBench Bench;
	FWorldBuilderFilmEditor& Film = Bench.Films();
	Film.Select(FWorldBuilderFilmItem(EKind::Clip, 99));
	Film.DeleteSelected();
	TestFalse(TEXT("Delete with nothing chosen leaves no undo step"), Bench.History.GetCanUndo());
	TestFalse(TEXT("A wrong index does not leave a selection"), Film.GetSelected().GetIsSet());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderFilmEditorTrimDragTest, "RTS.WorldBuilder.FilmEditorTrimDrag",
	WorldBuilderFilmEditorTestsPrivate::Flags)

bool FWorldBuilderFilmEditorTrimDragTest::RunTest(const FString&)
{
	using namespace WorldBuilderFilmEditorTestsPrivate;
	FWorldBuilderMission Mission;
	Mission.FilmClips.Add(MakeSound());
	FBench Bench(Mission);
	FWorldBuilderFilmEditor& Film = Bench.Films();
	const FWorldBuilderFilmItem Item(EKind::Clip, 0);
	constexpr float Edge = 10.f;
	constexpr float SoundSeconds = 12.f;
	Film.BeginDrag(Item, EGrip::EndEdge, Edge, SoundSeconds);
	Film.DragTo(5.f, true);
	Film.DragTo(9.f, true);
	const FWorldBuilderFilmClip* const Clip = Film.GetClip();
	if (not TestNotNull(TEXT("The dragged voice remains selected"), Clip))
	{
		return false;
	}
	TestEqual(TEXT("The last mouse position fixes the edge"), Clip->GetEnd(), 9.f);
	TestEqual(TEXT("Fades recover when the clip grows back"), Clip->FadeIn, MakeSound().FadeIn);
	TestFalse(TEXT("A preview move does not create an undo step"), Bench.History.GetCanUndo());
	Film.EndDrag();
	TestEqual(TEXT("One gesture makes one undo step"), Bench.History.GetUndoCount(), 1);
	Bench.Undo();
	TestTrue(TEXT("Undo restores the whole voice piece"), Bench.Map->Mission.FilmClips == Mission.FilmClips);
	Bench.Redo();
	TestEqual(TEXT("Redo restores the released edge"), Bench.Map->Mission.FilmClips[0].GetEnd(), 9.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderFilmEditorCancelDragTest, "RTS.WorldBuilder.FilmEditorCancelDrag",
	WorldBuilderFilmEditorTestsPrivate::Flags)

bool FWorldBuilderFilmEditorCancelDragTest::RunTest(const FString&)
{
	using namespace WorldBuilderFilmEditorTestsPrivate;
	FWorldBuilderMission Mission;
	Mission.FilmClips.Add(MakeSound());
	FBench Bench(Mission);
	FWorldBuilderFilmEditor& Film = Bench.Films();
	Film.BeginDrag(FWorldBuilderFilmItem(EKind::Clip, 0), EGrip::StartEdge, 4.f, 12.f);
	Film.DragTo(9.f, true);
	TestEqual(TEXT("A left trim previews the new part of the recording"), Bench.Map->Mission.FilmClips[0].SoundOffset, 5.f);
	Film.CancelDrag();
	TestTrue(TEXT("Cancelling restores the complete document mission"), Bench.Map->Mission == Mission);
	TestFalse(TEXT("Cancelling never leaves an undo step"), Bench.History.GetCanUndo());
	TestFalse(TEXT("Cancelling removes the drag ghost"), Film.GetDragOrigin().IsSet());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderFilmEditorNoChangeDragTest, "RTS.WorldBuilder.FilmEditorNoChangeDrag",
	WorldBuilderFilmEditorTestsPrivate::Flags)

bool FWorldBuilderFilmEditorNoChangeDragTest::RunTest(const FString&)
{
	using namespace WorldBuilderFilmEditorTestsPrivate;
	FWorldBuilderMission Mission;
	Mission.Shots.Add(MakeShot(TEXT("Road")));
	FBench Bench(Mission);
	FWorldBuilderFilmEditor& Film = Bench.Films();
	constexpr float Held = 5.f;
	Film.BeginDrag(FWorldBuilderFilmItem(EKind::Shot, 0), EGrip::EndEdge, Held, 0.f);
	Film.DragTo(NaN, false);
	Film.DragTo(Infinity, false);
	Film.DragTo(10.f, false);
	Film.DragTo(Held, false);
	Film.EndDrag();
	TestTrue(TEXT("A drag back to the original edge leaves the film alone"), Bench.Map->Mission == Mission);
	TestFalse(TEXT("Returning to the original edge makes no undo step"), Bench.History.GetCanUndo());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderFilmEditorReorderTest, "RTS.WorldBuilder.FilmEditorReorder",
	WorldBuilderFilmEditorTestsPrivate::Flags)

bool FWorldBuilderFilmEditorReorderTest::RunTest(const FString&)
{
	using namespace WorldBuilderFilmEditorTestsPrivate;
	FWorldBuilderMission Mission;
	Mission.Shots = {MakeShot(TEXT("Road")), MakeShot(TEXT("Other"), 1), MakeShot(TEXT("River")), MakeShot(TEXT("Hill"))};
	FBench Bench(Mission);
	FWorldBuilderFilmEditor& Film = Bench.Films();
	Film.BeginDrag(FWorldBuilderFilmItem(EKind::Shot, 0), EGrip::Body, 2.5f, 0.f);
	Film.DragTo(14.f, false);
	TestEqual(TEXT("The dragged shot crosses both shots of its film"), Bench.Editor.GetSelectedShot(), 3);
	Film.DragTo(8.f, false);
	Film.EndDrag();
	const FWorldBuilderShot* const Selected = Bench.Editor.GetShot();
	if (not TestNotNull(TEXT("The moved shot remains chosen"), Selected))
	{
		return false;
	}
	TestEqual(TEXT("Selection follows the shot even when the mouse doubles back"), Selected->Caption, FString(TEXT("Road")));
	TestEqual(TEXT("The last position moves it just behind the river"), Bench.Editor.GetSelectedShot(), 2);
	TestTrue(TEXT("The other film stays in place"), Bench.Map->Mission.Shots[1] == Mission.Shots[1]);
	Bench.Undo();
	TestTrue(TEXT("One undo returns the original order"), Bench.Map->Mission.Shots == Mission.Shots);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderFilmEditorMagnetTest, "RTS.WorldBuilder.FilmEditorMagnet",
	WorldBuilderFilmEditorTestsPrivate::Flags)

bool FWorldBuilderFilmEditorMagnetTest::RunTest(const FString&)
{
	using namespace WorldBuilderFilmEditorTestsPrivate;
	FWorldBuilderMission Mission;
	Mission.Shots.Add(MakeShot(TEXT("Road")));
	Mission.FilmMarkers.AddDefaulted();
	FBench Bench(Mission);
	FWorldBuilderFilmEditor& Film = Bench.Films();
	Film.GetView().SetWidth(100.f);
	constexpr float Edge = 5.f;
	constexpr float Held = 0.f;
	const float Near = Edge + Film.GetView().GetSecondsFor(8.f);
	const float Far = Edge + Film.GetView().GetSecondsFor(12.f);
	Film.BeginDrag(FWorldBuilderFilmItem(EKind::Marker, 0), EGrip::Body, Held, 0.f);
	Film.DragTo(Far, false);
	TestFalse(TEXT("The magnet does not reach twelve screen units"), Film.GetSnapLine().IsSet());
	Film.DragTo(Near, false);
	TestTrue(TEXT("The magnet reaches eight screen units"), Film.GetSnapLine().IsSet());
	TestEqual(TEXT("The flag sticks to the end of the shot"), Bench.Map->Mission.FilmMarkers[0].Seconds, Edge);
	Film.DragTo(Near, true);
	TestFalse(TEXT("Alt takes the flag off the magnet"), Film.GetSnapLine().IsSet());
	TestEqual(TEXT("With Alt the flag follows the cursor"), Bench.Map->Mission.FilmMarkers[0].Seconds, Near);
	Film.EndDrag();
	TestEqual(TEXT("Moving the flag makes one undo step"), Bench.History.GetUndoCount(), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderFilmEditorUndoSelectionTest, "RTS.WorldBuilder.FilmEditorUndoSelection",
	WorldBuilderFilmEditorTestsPrivate::Flags)

bool FWorldBuilderFilmEditorUndoSelectionTest::RunTest(const FString&)
{
	using namespace WorldBuilderFilmEditorTestsPrivate;
	FBench Bench;
	FWorldBuilderFilmEditor& Film = Bench.Films();
	Film.SetHasMagnet(false);
	if (not TestTrue(TEXT("A sound can be placed even before there are shots"), Film.AddClip(MakeSound(), 4.f)))
	{
		return false;
	}
	Film.SetPlayhead(9.f);
	Bench.Undo();
	TestFalse(TEXT("Undo clears the choice of a sound that is gone"), Film.GetSelected().GetIsSet());
	TestEqual(TEXT("Undo keeps the playhead inside the film"), Film.GetPlayhead(), 0.f);
	Bench.Redo();
	TestEqual(TEXT("Redo brings the sound back"), Bench.Map->Mission.FilmClips.Num(), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderFilmEditorUndoHeldDragTest, "RTS.WorldBuilder.FilmEditorUndoHeldDrag",
	WorldBuilderFilmEditorTestsPrivate::Flags)

bool FWorldBuilderFilmEditorUndoHeldDragTest::RunTest(const FString&)
{
	using namespace WorldBuilderFilmEditorTestsPrivate;
	FWorldBuilderMission Mission;
	Mission.Shots.Add(MakeShot(TEXT("Road")));
	FBench Bench(Mission);
	FWorldBuilderFilmEditor& Film = Bench.Films();
	Film.BeginDrag(FWorldBuilderFilmItem(EKind::Shot, 0), EGrip::EndEdge, 5.f, 0.f);
	Film.DragTo(8.f, true);
	Bench.Editor.FinishEdit();
	Bench.Undo();
	TestFalse(TEXT("Undo lets go of the edge still held by the mouse"), Film.GetIsDragging());
	Film.DragTo(6.f, true);
	Film.EndDrag();
	TestTrue(TEXT("Later mouse events cannot bring back the undone trim"), Bench.Map->Mission == Mission);
	TestTrue(TEXT("The finished drag is available for redo"), Bench.History.GetCanRedo());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderFilmEditorHardCutUndoTest, "RTS.WorldBuilder.FilmEditorHardCutUndo",
	WorldBuilderFilmEditorTestsPrivate::Flags)

bool FWorldBuilderFilmEditorHardCutUndoTest::RunTest(const FString&)
{
	using namespace WorldBuilderFilmEditorTestsPrivate;
	FWorldBuilderMission Mission;
	FWorldBuilderShot Shot = MakeShot(TEXT("Road"));
	Shot.From.Focus = FVector2D(800.0, 0.0);
	Shot.To = Shot.From;
	Mission.Shots.Add(Shot);
	FBench Bench(Mission);
	FWorldBuilderFilmEditor& Film = Bench.Films();
	Film.EditShot(FText::FromString(TEXT("Change blend")), [](FWorldBuilderShot& Edited)
	{
		Edited.BlendSeconds = 0.f;
	});
	const FWorldBuilderView Before;
	TestTrue(TEXT("A hard cut switches to the shot immediately"),
		WorldBuilderShots::GetViewAt(Bench.Map->Mission.Shots, Before, 0.f) == Shot.From);
	Bench.Undo();
	TestTrue(TEXT("Undo brings back the original transition"),
		WorldBuilderShots::GetViewAt(Bench.Map->Mission.Shots, Before, 0.f) == Before);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderFilmEditorSnapNewTest, "RTS.WorldBuilder.FilmEditorSnapNew",
	WorldBuilderFilmEditorTestsPrivate::Flags)

bool FWorldBuilderFilmEditorSnapNewTest::RunTest(const FString&)
{
	using namespace WorldBuilderFilmEditorTestsPrivate;
	FWorldBuilderMission Mission;
	Mission.FilmClips = {MakeSound()};
	FBench Bench(Mission);
	FWorldBuilderFilmEditor& Film = Bench.Films();
	constexpr float SoundEnd = 10.f;
	constexpr float Length = 3.f;
	const float Near = SoundEnd + Film.GetView().GetSecondsFor(5.f);
	const FWorldBuilderFilmSnap Shown = Film.SnapNew(Near, Length);
	TestEqual(TEXT("a new piece is shown against the end of the sound"), Shown.Seconds, SoundEnd);
	TestTrue(TEXT("with a line there"), Shown.Line.IsSet());

	FWorldBuilderFilmClip Clip = MakeSound();
	Clip.Seconds = Length;
	TestTrue(TEXT("it is added"), Film.AddClip(Clip, Near));
	TestEqual(TEXT("where it was shown"), Bench.Map->Mission.FilmClips.Last().Start, Shown.Seconds);
	TestFalse(TEXT("no place for a time that is no number"), Film.SnapNew(NaN, Length).Line.IsSet());
	return true;
}

#endif
