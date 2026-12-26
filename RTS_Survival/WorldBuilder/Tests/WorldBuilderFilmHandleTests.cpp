// Copyright (C) Bas Blokzijl - All rights reserved.

// The cameras of a film that can be dragged on the small map and in the picture, and where the picture goes on the screen.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderFilmHandles.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderHistory.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderMissionEditor.h"
#include "RTS_Survival/WorldBuilder/UI/WorldBuilderPictureFrame.h"

namespace WorldBuilderFilmHandleTestsPrivate
{
	using EHandle = EWorldBuilderFilmHandle;

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr double HalfExtentCm = 20000.0;
	constexpr double RadiusCm = 500.0;
	constexpr bool bIsFinal = true;
	const FVector2D StillPlace(1000.0, 2000.0);
	const FVector2D StartPlace(-4000.0, 0.0);
	const FVector2D EndPlace(4000.0, 0.0);
	const FVector2D BlastPlace(0.0, 6000.0);
	const FWorldBuilderFilmItem StillShot{EWorldBuilderFilmItem::Shot, 0};
	const FWorldBuilderFilmItem MovingShot{EWorldBuilderFilmItem::Shot, 1};
	const FWorldBuilderFilmItem Blast{EWorldBuilderFilmItem::Clip, 0};

	/** Film 0 has a camera that stays and one that moves, an explosion and a sound; film 1 has a shot of its own. */
	struct FHandleBench
	{
		FHandleBench()
			: Map(FWorldBuilderDocument::MakeNew(TEXT("Unit test"), TEXT("Test"), WorldBuilderLimits::SmallMapComponents))
			, Catalog(*NewObject<UWorldBuilderCatalog>(GetTransientPackage()))
		{
			Map->Header.Type = EWorldBuilderMapType::Mission;
			AddShot(0, StillPlace, StillPlace);
			AddShot(0, StartPlace, EndPlace);
			AddShot(1, BlastPlace, BlastPlace);
			FWorldBuilderFilmClip Clip;
			Clip.Track = EWorldBuilderFilmTrack::World;
			Clip.Position = BlastPlace;
			Map->Mission.FilmClips.Add(Clip);
			Clip.Track = EWorldBuilderFilmTrack::Sound;
			Map->Mission.FilmClips.Add(Clip);
			Editor.Begin(*Map, Catalog, [this](FWorldBuilderEdit&& Edit) { History.Add(MoveTemp(Edit)); });
		}

		void AddShot(const int32 Film, const FVector2D& From, const FVector2D& To) const
		{
			FWorldBuilderShot Shot;
			Shot.Flight = Film;
			Shot.From.Focus = From;
			Shot.To.Focus = To;
			Map->Mission.Shots.Add(Shot);
		}

		TArray<FWorldBuilderFilmHandle> List(const FWorldBuilderFilmItem& Selected = {}) const
		{
			return WorldBuilderFilmHandles::List(Map->Mission, 0, Selected);
		}

		/** Drags as the mouse does: a step on the way, and the last one. */
		void Drag(const FWorldBuilderFilmHandle& Handle, const FVector2D& Place)
		{
			constexpr double Half = 0.5;
			WorldBuilderFilmHandles::Move(Editor.GetFilms(), Handle, Place * Half, HalfExtentCm, false);
			WorldBuilderFilmHandles::Move(Editor.GetFilms(), Handle, Place, HalfExtentCm, bIsFinal);
		}

		const FWorldBuilderShot& GetShot(const int32 Index) const { return Map->Mission.Shots[Index]; }

		TSharedRef<FWorldBuilderDocument> Map;
		UWorldBuilderCatalog& Catalog;
		FWorldBuilderHistory History;
		FWorldBuilderMissionEditor Editor;
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderFilmHandleListTest, "RTS.WorldBuilder.Films.HandleList",
                                 WorldBuilderFilmHandleTestsPrivate::Flags)

bool FWorldBuilderFilmHandleListTest::RunTest(const FString& Parameters)
{
	using namespace WorldBuilderFilmHandleTestsPrivate;
	const FHandleBench Bench;
	const TArray<FWorldBuilderFilmHandle> All = Bench.List();
	TestEqual(TEXT("One for the still camera, two for the moving one, one for the explosion"), All.Num(), 4);
	TestTrue(TEXT("A still camera is one place"), All.Contains(FWorldBuilderFilmHandle{EHandle::Shot, StillShot, StillPlace}));
	TestTrue(TEXT("Start of the moving one"), All.Contains(FWorldBuilderFilmHandle{EHandle::ShotStart, MovingShot, StartPlace}));
	TestTrue(TEXT("Its end"), All.Contains(FWorldBuilderFilmHandle{EHandle::ShotEnd, MovingShot, EndPlace}));
	TestTrue(TEXT("The explosion"), All.Contains(FWorldBuilderFilmHandle{EHandle::Effect, Blast, BlastPlace}));
	TestEqual(TEXT("What is chosen is drawn last"), Bench.List(Blast).Last().Item.Kind, EWorldBuilderFilmItem::Clip);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderFilmHandleNearTest, "RTS.WorldBuilder.Films.HandleNear",
                                 WorldBuilderFilmHandleTestsPrivate::Flags)

bool FWorldBuilderFilmHandleNearTest::RunTest(const FString& Parameters)
{
	using namespace WorldBuilderFilmHandleTestsPrivate;
	const FHandleBench Bench;
	const auto Find = [&Bench](const FVector2D& Place, const FWorldBuilderFilmItem& Selected = {})
	{
		return WorldBuilderFilmHandles::FindNear(Bench.List(Selected), Selected, Place, RadiusCm);
	};
	TestFalse(TEXT("Nothing there"), Find(FVector2D(15000.0)).IsSet());
	const FVector2D Beside(RadiusCm * 0.9, 0.0);
	const TOptional<FWorldBuilderFilmHandle> Near = Find(StartPlace + Beside);
	TestTrue(TEXT("A click beside it counts"), Near.IsSet() && Near->Kind == EHandle::ShotStart);
	Bench.Map->Mission.Shots[0].From.Focus = StartPlace + Beside;
	Bench.Map->Mission.Shots[0].To.Focus = StartPlace + Beside;
	const TOptional<FWorldBuilderFilmHandle> Nearest = Find(StartPlace + Beside);
	TestTrue(TEXT("The nearest of two"), Nearest.IsSet() && Nearest->Item == StillShot);
	const TOptional<FWorldBuilderFilmHandle> Chosen = Find(StartPlace + Beside, MovingShot);
	TestTrue(TEXT("But the chosen one first"), Chosen.IsSet() && Chosen->Item == MovingShot);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderFilmHandleMoveTest, "RTS.WorldBuilder.Films.HandleMove",
                                 WorldBuilderFilmHandleTestsPrivate::Flags)

bool FWorldBuilderFilmHandleMoveTest::RunTest(const FString& Parameters)
{
	using namespace WorldBuilderFilmHandleTestsPrivate;
	FHandleBench Bench;
	const FWorldBuilderMission Before = Bench.Map->Mission;
	const FVector2D Goal(3000.0, -3000.0);
	const FWorldBuilderFilmHandle Still{EHandle::Shot, StillShot, StillPlace};
	// The first shot is chosen when a map opens.
	Bench.Editor.GetFilms().ClearSelection();
	Bench.Drag(Still, Goal);
	TestTrue(TEXT("What is not chosen does not move"), Bench.Map->Mission == Before);

	Bench.Editor.GetFilms().Select(StillShot);
	Bench.Drag(WorldBuilderFilmHandles::Grab(Still, false), Goal);
	TestTrue(TEXT("A still camera moves as a whole"), Bench.GetShot(0).From.Focus == Goal && Bench.GetShot(0).To.Focus == Goal);
	TestEqual(TEXT("A drag is one step of undo"), Bench.History.GetRevision() > 0 && Bench.History.GetCanUndo(), true);

	Bench.Drag(WorldBuilderFilmHandles::Grab(Still, true), StillPlace);
	TestTrue(TEXT("With Shift its end alone moves"), Bench.GetShot(0).From.Focus == Goal && Bench.GetShot(0).To.Focus == StillPlace);

	Bench.Editor.GetFilms().Select(MovingShot);
	Bench.Drag({EHandle::ShotStart, MovingShot, StartPlace}, FVector2D(-90000.0, 100.0));
	TestTrue(TEXT("Only the start moves, and stays on the map"),
	         Bench.GetShot(1).From.Focus == FVector2D(-HalfExtentCm, 100.0) && Bench.GetShot(1).To.Focus == EndPlace);
	const FWorldBuilderMission Moved = Bench.Map->Mission;
	Bench.Drag({EHandle::ShotStart, MovingShot, StartPlace}, FVector2D(NAN, 0.0));
	TestTrue(TEXT("A place that is no number is not taken"), Bench.Map->Mission == Moved);

	Bench.Editor.GetFilms().Select(Blast);
	Bench.Drag({EHandle::Effect, Blast, BlastPlace}, Goal);
	TestTrue(TEXT("The explosion moves"), Bench.Map->Mission.FilmClips[0].Position == Goal);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderScreenPartTest, "RTS.WorldBuilder.Films.ScreenPart",
                                 WorldBuilderFilmHandleTestsPrivate::Flags)

bool FWorldBuilderScreenPartTest::RunTest(const FString& Parameters)
{
	const FVector2D Screen(1920.0, 1080.0);
	const FVector2D Corner(480.0, 80.0);
	const FVector2D Room(960.0, 700.0);
	const FWorldBuilderScreenPart Part = FWorldBuilderScreenPart::Fit(Corner, Room, Screen);
	TestTrue(TEXT("The shape of the screen"), Part.Size.Equals(FVector2D(0.5)));
	TestTrue(TEXT("In the middle of the room"), (Part.Origin * Screen).Equals(FVector2D(480.0, 160.0)));
	const FWorldBuilderScreenPart Low = FWorldBuilderScreenPart::Fit(Corner, FVector2D(960.0, 270.0), Screen);
	TestTrue(TEXT("A low room counts too"), Low.Size.Equals(FVector2D(0.25)) && (Low.Origin * Screen).Equals(FVector2D(720.0, 80.0)));
	const FVector2D Refused[] = {FVector2D(0.0, 700.0), FVector2D(-50.0, 700.0)};
	for (const FVector2D& Bad : Refused)
	{
		const FWorldBuilderScreenPart Whole = FWorldBuilderScreenPart::Fit(Corner, Bad, Screen);
		TestTrue(TEXT("Without room the whole screen stays"), Whole.Size == FVector2D::UnitVector && Whole.Origin == FVector2D::ZeroVector);
	}
	const FWorldBuilderScreenPart NoScreen = FWorldBuilderScreenPart::Fit(Corner, Room, FVector2D::ZeroVector);
	TestTrue(TEXT("A window without a size changes nothing"), NoScreen.Size == FVector2D::UnitVector);
	return true;
}

#endif
