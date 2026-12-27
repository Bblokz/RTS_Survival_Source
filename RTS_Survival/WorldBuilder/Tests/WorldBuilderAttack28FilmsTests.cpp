// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Math/RandomStream.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderSoundList.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderFilmList.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderFilmHandles.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderFilmLibrary.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderHistory.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderMissionEditor.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderFilmCues.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderTitleText.h"

namespace WorldBuilderAttack28FilmsPrivate
{
	using EItem = EWorldBuilderFilmItem;
	using EGrip = EWorldBuilderFilmGrip;
	using ETrack = EWorldBuilderFilmTrack;
	using EEffect = EWorldBuilderFilmEffect;

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr float Start = 0.f;
	constexpr float Half = 0.5f;
	constexpr float ShotSeconds = 8.f;
	constexpr int32 First = 0;
	constexpr int32 Intro = WorldBuilderFilmList::Intro;
	constexpr bool bIgnoresMagnet = true;
	constexpr bool bPreview = false;
	constexpr bool bFinal = true;
	constexpr bool bPlaying = true;
	constexpr bool bScrubbing = false;

	struct FBench
	{
		explicit FBench(const FWorldBuilderMission& Mission = FWorldBuilderMission())
			: Map(FWorldBuilderDocument::MakeNew(TEXT("Cutting Room Work"), TEXT("Test"), WorldBuilderLimits::SmallMapComponents))
		{
			Map->Header.Type = EWorldBuilderMapType::Mission;
			Map->Mission = Mission;
			const UWorldBuilderCatalog& Catalog = *NewObject<UWorldBuilderCatalog>(GetTransientPackage());
			Editor.Begin(*Map, Catalog, [this](FWorldBuilderEdit&& Edit)
			{
				History.Add(MoveTemp(Edit));
			});
			Films().SetHasMagnet(false);
		}

		FWorldBuilderFilmEditor& Films()
		{
			return Editor.GetFilms();
		}

		void Undo()
		{
			Editor.FinishEdit();
			if (const FWorldBuilderEdit* const Edit = History.Undo(*Map, Map->Terrain))
			{
				Editor.CheckSelection(Edit->MissionAfter.GetPtrOrNull());
			}
		}

		void Redo()
		{
			Editor.FinishEdit();
			if (const FWorldBuilderEdit* const Edit = History.Redo(*Map, Map->Terrain))
			{
				Editor.CheckSelection(Edit->MissionBefore.GetPtrOrNull());
			}
		}

		TSharedRef<FWorldBuilderDocument> Map;
		FWorldBuilderHistory History;
		FWorldBuilderMissionEditor Editor;
	};

	FWorldBuilderShot MakeShot(const TCHAR* const Caption = TEXT(""))
	{
		constexpr double TravelCm = 12000.0;
		FWorldBuilderShot Shot;
		Shot.Seconds = ShotSeconds;
		Shot.From.Focus = FVector2D::ZeroVector;
		Shot.To.Focus = FVector2D(TravelCm, 0.0);
		Shot.Caption = Caption;
		return Shot;
	}

	TSharedPtr<FWorldBuilderDocument> Reopen(const FWorldBuilderDocument& Map)
	{
		FText Error;
		return FWorldBuilderDocument::FromBytes(Map.ToBytes(), Error);
	}

	void Drag(FWorldBuilderFilmEditor& Film, const FWorldBuilderFilmItem Item, const EGrip Grip, const float From, const float To)
	{
		constexpr float NoSoundLimit = 0.f;
		Film.BeginDrag(Item, Grip, From, NoSoundLimit);
		Film.DragTo(To, bIgnoresMagnet);
		Film.EndDrag();
	}

	void SetTitleLength(FWorldBuilderFilmEditor& Film, const float Seconds, const bool bIsFinal)
	{
		Film.EditClip(FText::FromString(TEXT("Length")), [Seconds](FWorldBuilderFilmClip& Clip)
		{
			Clip.Seconds = Seconds;
		}, bIsFinal);
	}

	constexpr int32 Second = 1;
	constexpr int32 Flight = Intro + 1;
	constexpr int32 MarkerCount = 2;

	struct FFlagTimes
	{
		float Time[MarkerCount] = {Start, Start};
	};

	FWorldBuilderMission MakeFlagMission()
	{
		FWorldBuilderMission Mission;
		Mission.Shots = {MakeShot(TEXT("Bridge")), MakeShot(TEXT("Crossing"))};
		Mission.Shots[Second].Flight = Flight;
		Mission.FilmMarkers.SetNum(MarkerCount);
		Mission.FilmMarkers[First].Note = TEXT("Bridge cue");
		Mission.FilmMarkers[Second].Note = TEXT("Crossing cue");
		Mission.FilmMarkers[Second].Film = Flight;
		return Mission;
	}

	bool MatchesFlags(const FWorldBuilderMission& Mission, const FFlagTimes& Expected)
	{
		const TArray<FWorldBuilderFilmMarker>& Markers = Mission.FilmMarkers;
		return Markers.Num() == MarkerCount
			&& Markers[First].Film == Intro && Markers[First].Seconds == Expected.Time[First]
			&& Markers[Second].Film == Flight && Markers[Second].Seconds == Expected.Time[Second];
	}

	void WalkFlagStep(FBench& Bench, TArray<FFlagTimes>& States, int32& Position, const FRandomStream& Random)
	{
		constexpr int32 Undo = 0;
		constexpr int32 Redo = 1;
		constexpr int32 Move = 2;
		const int32 Command = Random.RandRange(Undo, Move);
		if (Command == Undo)
		{
			Bench.Undo();
			Position = FMath::Max(First, Position - 1);
			return;
		}
		if (Command == Redo)
		{
			Bench.Redo();
			Position = FMath::Min(States.Num() - 1, Position + 1);
			return;
		}
		FFlagTimes Next = States[Position];
		const int32 Which = Random.RandRange(First, Second);
		const float Old = Next.Time[Which];
		constexpr int32 LastTime = static_cast<int32>(ShotSeconds) - 1;
		Next.Time[Which] = static_cast<float>((static_cast<int32>(Old) + Random.RandRange(1, LastTime)) % (LastTime + 1));
		Bench.Films().OpenFilm(Which == First ? Intro : Flight);
		Drag(Bench.Films(), FWorldBuilderFilmItem(EItem::Marker, Which), EGrip::Body, Old, Next.Time[Which]);
		States.SetNum(Position + 1);
		Position = States.Add(Next);
	}

	void CheckFlagWalk(FAutomationTestBase& Test, const int32 Seed)
	{
		constexpr int32 Steps = 24;
		FBench Bench(MakeFlagMission());
		const TArray<uint8> Original = Bench.Map->ToBytes();
		const FRandomStream Random(Seed);
		TArray<FFlagTimes> States{FFlagTimes()};
		int32 Position = First;
		for (int32 Step = First; Step < Steps; ++Step)
		{
			WalkFlagStep(Bench, States, Position, Random);
			const FString Expectation = FString::Printf(TEXT("Both films keep their own flag times after step %d of seed %d"), Step, Seed);
			if (not Test.TestTrue(Expectation, MatchesFlags(Bench.Map->Mission, States[Position])))
			{
				return;
			}
		}
		const TSharedPtr<FWorldBuilderDocument> Opened = Reopen(*Bench.Map);
		Test.TestTrue(TEXT("Reopening keeps the flags of both films at the modelled times"),
			Opened.IsValid() && MatchesFlags(Opened->Mission, States[Position]));
		for (int32 Step = Position; Step > First; --Step)
		{
			Bench.Undo();
		}
		Test.TestTrue(TEXT("Undoing the surviving branch restores the original map bytes"), Bench.Map->ToBytes() == Original);
		for (int32 Step = First; Step < Position; ++Step)
		{
			Bench.Redo();
		}
		Test.TestTrue(TEXT("Redoing to the saved step restores both saved flag times"), MatchesFlags(Bench.Map->Mission, States[Position]));
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack28FilmsUndoReorderDoesNotSelectAnotherShotTest,
	"RTS.WorldBuilder.Attack28.FilmsUndoReorderDoesNotSelectAnotherShot", WorldBuilderAttack28FilmsPrivate::Flags)

bool FWorldBuilderAttack28FilmsUndoReorderDoesNotSelectAnotherShotTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack28FilmsPrivate;
	const FWorldBuilderShot Bridge = MakeShot(TEXT("Bridge"));
	const FWorldBuilderShot Crossing = MakeShot(TEXT("Crossing"));
	FWorldBuilderMission Mission;
	Mission.Shots = {Bridge, Crossing};
	FBench Bench(Mission);
	FWorldBuilderFilmEditor& Film = Bench.Films();
	const float MiddleOfFirst = ShotSeconds * Half;
	const float EndOfFilm = ShotSeconds + ShotSeconds;
	Drag(Film, FWorldBuilderFilmItem(EItem::Shot, First), EGrip::Body, MiddleOfFirst, EndOfFilm);
	const TArray<FWorldBuilderShot>& Shots = Bench.Map->Mission.Shots;
	if (not TestTrue(TEXT("Dragging the first shot past the second moves it behind the second"),
		Shots.Num() == Mission.Shots.Num() && Shots.Last() == Bridge))
	{
		return false;
	}
	Bench.Undo();
	TestTrue(TEXT("Undo puts the two shots back in their original order"), Bench.Map->Mission.Shots == Mission.Shots);
	const FWorldBuilderShot* const Selected = Bench.Editor.GetShot();
	TestTrue(TEXT("Undo either keeps the dragged bridge shot selected or clears the selection"), not Selected || *Selected == Bridge);
	Film.DeleteSelected();
	TestTrue(TEXT("Delete after undo cannot remove the untouched crossing shot"), Bench.Map->Mission.Shots.Contains(Crossing));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack28FilmsLengthSliderRoundTripKeepsFadesTest,
	"RTS.WorldBuilder.Attack28.FilmsLengthSliderRoundTripKeepsFades", WorldBuilderAttack28FilmsPrivate::Flags)

bool FWorldBuilderAttack28FilmsLengthSliderRoundTripKeepsFadesTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack28FilmsPrivate;
	constexpr float TitleLength = 6.f;
	constexpr float ShortLength = 1.f;
	constexpr float FadeSeconds = 2.f;
	FBench Bench;
	FWorldBuilderFilmClip Title;
	Title.Text = TEXT("The Ridge");
	Title.Seconds = TitleLength;
	Title.FadeIn = FadeSeconds;
	Title.FadeOut = FadeSeconds;
	FWorldBuilderFilmEditor& Film = Bench.Films();
	if (not TestTrue(TEXT("The title with two fades can be added"), Film.AddClip(Title, Start)))
	{
		return false;
	}
	const int32 StepsBefore = Bench.History.GetUndoCount();
	const TArray<uint8> Before = Bench.Map->ToBytes();
	SetTitleLength(Film, ShortLength, bPreview);
	SetTitleLength(Film, TitleLength, bPreview);
	SetTitleLength(Film, TitleLength, bFinal);
	TestTrue(TEXT("Returning the length slider to its starting point leaves both fades unchanged"),
		Bench.Map->Mission.FilmClips[First] == Title);
	TestEqual(TEXT("A length gesture that returns to the same value does not consume an undo step"), Bench.History.GetUndoCount(), StepsBefore);
	TestTrue(TEXT("Saving after the released slider preserves the original title"), Bench.Map->ToBytes() == Before);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack28FilmsReturningMapPinRestoresCutPathTest,
	"RTS.WorldBuilder.Attack28.FilmsReturningMapPinRestoresCutPath", WorldBuilderAttack28FilmsPrivate::Flags)

bool FWorldBuilderAttack28FilmsReturningMapPinRestoresCutPathTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack28FilmsPrivate;
	constexpr float CutAt = ShotSeconds * Half;
	constexpr float SampleTime = (ShotSeconds - CutAt) * Half;
	const FVector2D Pull(0.0, 2000.0);
	FWorldBuilderMission Mission;
	Mission.Shots.Add(MakeShot());
	FBench Bench(Mission);
	FWorldBuilderFilmEditor& Film = Bench.Films();
	if (not TestTrue(TEXT("The blade makes a second half of a moving shot"), Film.Split(FWorldBuilderFilmItem(EItem::Shot, First), CutAt)))
	{
		return false;
	}
	const FWorldBuilderFilmItem Tail = Film.GetSelected();
	const FWorldBuilderShot Before = Bench.Map->Mission.Shots[Tail.Index];
	const FVector2D End = WorldBuilderShots::GetEndView(Before).Focus;
	const FWorldBuilderFilmHandle AtBeginning{EWorldBuilderFilmHandle::ShotEnd, Tail, End};
	const FWorldBuilderFilmHandle Pulled{EWorldBuilderFilmHandle::ShotEnd, Tail, End + Pull};
	const float HalfExtent = Bench.Map->Header.GetHalfExtentCm();
	const int32 StepsBefore = Bench.History.GetUndoCount();
	WorldBuilderFilmHandles::Move(Film, Pulled, Pulled.Place, HalfExtent, bPreview);
	WorldBuilderFilmHandles::Move(Film, AtBeginning, AtBeginning.Place, HalfExtent, bPreview);
	Bench.Editor.FinishEdit();
	const FWorldBuilderShot& After = Bench.Map->Mission.Shots[Tail.Index];
	TestTrue(TEXT("Returning the pin restores the camera partway through the cut half as well as at the ends"),
		WorldBuilderShots::GetOwnView(After, SampleTime).Focus.Equals(WorldBuilderShots::GetOwnView(Before, SampleTime).Focus));
	TestEqual(TEXT("Releasing at the original position leaves no extra undo step"), Bench.History.GetUndoCount(), StepsBefore);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack28FilmsBladeDoesNotRetypeCompletedOrderTest,
	"RTS.WorldBuilder.Attack28.FilmsBladeDoesNotRetypeCompletedOrder", WorldBuilderAttack28FilmsPrivate::Flags)

bool FWorldBuilderAttack28FilmsBladeDoesNotRetypeCompletedOrderTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack28FilmsPrivate;
	constexpr float CutAt = ShotSeconds * Half;
	constexpr float AfterCut = CutAt + 0.03125f;
	FWorldBuilderMission Mission;
	Mission.Shots.Add(MakeShot());
	FBench Bench(Mission);
	FWorldBuilderFilmClip Order;
	Order.Preset = EWorldBuilderTitlePreset::Order;
	Order.Seconds = ShotSeconds;
	Order.Text = TEXT("Hold the north bridge");
	FWorldBuilderFilmEditor& Film = Bench.Films();
	if (not TestTrue(TEXT("The order is on the timeline"), Film.AddClip(Order, Start)))
	{
		return false;
	}
	const FWorldBuilderFilmItem Whole = Film.GetSelected();
	TestEqual(TEXT("The original order has already finished typing at this time"),
		WorldBuilderTitleText::GetShownLetters(Order, Order.Text, AfterCut), INDEX_NONE);
	if (not TestTrue(TEXT("The blade cuts the order away from either of its edges"), Film.Split(Whole, CutAt)))
	{
		return false;
	}
	const int32 RightIndex = Film.GetSelected().Index;
	const TSharedPtr<FWorldBuilderDocument> Opened = Reopen(*Bench.Map);
	if (not TestTrue(TEXT("Both pieces of the order survive saving and opening"),
		Opened.IsValid() && Opened->Mission.FilmClips.IsValidIndex(RightIndex)))
	{
		return false;
	}
	const FWorldBuilderFilmClip& Right = Opened->Mission.FilmClips[RightIndex];
	TestTrue(TEXT("The right piece still shows the same order"), Right.Text.Equals(Order.Text, ESearchCase::CaseSensitive)
		&& WorldBuilderFilmClips::GetShown(Right, AfterCut) > 0.f);
	TestEqual(TEXT("An already visible order stays fully typed after the cut"), WorldBuilderTitleText::GetShownLetters(Right, Right.Text, AfterCut),
		INDEX_NONE);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack28FilmsExpiredFireDoesNotStartTest,
	"RTS.WorldBuilder.Attack28.FilmsExpiredFireDoesNotStart", WorldBuilderAttack28FilmsPrivate::Flags)

bool FWorldBuilderAttack28FilmsExpiredFireDoesNotStartTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack28FilmsPrivate;
	constexpr float FireStart = 0.25f;
	constexpr float FireEnd = 0.375f;
	FWorldBuilderMission Mission;
	Mission.Shots.Add(MakeShot());
	FBench Bench(Mission);
	FWorldBuilderFilmEditor& Film = Bench.Films();
	FWorldBuilderFilmClip Fire;
	Fire.Track = ETrack::World;
	Fire.Effect = EEffect::Fire;
	if (not TestTrue(TEXT("The fire can be placed on the World track"), Film.AddClip(Fire, FireStart)))
	{
		return false;
	}
	Drag(Film, Film.GetSelected(), EGrip::EndEdge, FireStart + Fire.Seconds, FireEnd);
	Bench.Undo();
	Bench.Redo();
	TestEqual(TEXT("Redo restores the short fire piece"), Bench.Map->Mission.FilmClips[First].GetEnd(), FireEnd);
	FWorldBuilderFilmCues Cues;
	Cues.Begin(Bench.Map->Mission.FilmClips, Film.GetFilmSeconds());
	Cues.Advance(Start, bPlaying);
	TestTrue(TEXT("The same fire ignites if playback reaches it in time"), Cues.Advance(FireStart, bPlaying).Effects.Contains(First));
	Cues.Begin(Bench.Map->Mission.FilmClips, Film.GetFilmSeconds());
	Cues.Advance(Start, bScrubbing);
	Cues.Advance(Start, bPlaying);
	const FWorldBuilderFilmStep LateFrame = Cues.Advance(Half, bPlaying);
	TestTrue(TEXT("A fire whose whole interval has passed does not ignite late"), LateFrame.Effects.IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack28FilmsFlagHistoryAcrossFilmsTest,
	"RTS.WorldBuilder.Attack28.FilmsFlagHistoryAcrossFilms", WorldBuilderAttack28FilmsPrivate::Flags)

bool FWorldBuilderAttack28FilmsFlagHistoryAcrossFilmsTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack28FilmsPrivate;
	constexpr int32 BridgeWalkSeed = 28031;
	constexpr int32 CrossingWalkSeed = 28057;
	CheckFlagWalk(*this, BridgeWalkSeed);
	CheckFlagWalk(*this, CrossingWalkSeed);
	return true;
}

#endif
