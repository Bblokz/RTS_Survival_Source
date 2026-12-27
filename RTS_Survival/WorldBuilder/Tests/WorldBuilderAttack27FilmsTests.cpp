// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderFilmList.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderFilmTimeline.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderFilmHandles.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderMissionEditor.h"

namespace WorldBuilderAttack27FilmsPrivate
{
	using EItem = EWorldBuilderFilmItem;
	using EHandle = EWorldBuilderFilmHandle;

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr int32 FirstIndex = 0;
	constexpr float FilmStart = 0.f;
	constexpr int32 Intro = WorldBuilderFilmList::Intro;

	struct FBench
	{
		explicit FBench(const FWorldBuilderMission& Mission = FWorldBuilderMission(),
		                const int32 Components = WorldBuilderLimits::SmallMapComponents)
			: Map(FWorldBuilderDocument::MakeNew(TEXT("Cutting Room Promises"), TEXT("Test"), Components))
		{
			Map->Header.Type = EWorldBuilderMapType::Mission;
			Map->Mission = Mission;
			const UWorldBuilderCatalog& Catalog = *NewObject<UWorldBuilderCatalog>(GetTransientPackage());
			Editor.Begin(*Map, Catalog, [](FWorldBuilderEdit&&) {});
		}

		FWorldBuilderFilmEditor& Films()
		{
			return Editor.GetFilms();
		}

		TSharedRef<FWorldBuilderDocument> Map;
		FWorldBuilderMissionEditor Editor;
	};

	FWorldBuilderFilmClip MakeTitle(const float Start, const float Seconds)
	{
		FWorldBuilderFilmClip Clip;
		Clip.Track = EWorldBuilderFilmTrack::Title;
		Clip.Text = TEXT("The North Bridge");
		Clip.Start = Start;
		Clip.Seconds = Seconds;
		return Clip;
	}

	TSharedPtr<FWorldBuilderDocument> Reopen(const FWorldBuilderDocument& Map)
	{
		FText Error;
		return FWorldBuilderDocument::FromBytes(Map.ToBytes(), Error);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack27FilmsDraftKeepsItsOwnPiecesTest,
	"RTS.WorldBuilder.Attack27.FilmsDraftKeepsItsOwnPieces", WorldBuilderAttack27FilmsPrivate::Flags)

bool FWorldBuilderAttack27FilmsDraftKeepsItsOwnPiecesTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack27FilmsPrivate;
	constexpr float TitleSeconds = 3.f;
	FBench Bench;
	FWorldBuilderFilmEditor& Film = Bench.Films();
	const int32 Draft = Bench.Editor.StartFilm();
	if (not TestTrue(TEXT("A draft film can have a title before its first shot"),
		Draft > Intro && Film.AddClip(MakeTitle(FilmStart, TitleSeconds), FilmStart)))
	{
		return false;
	}
	Film.OpenFilm(Intro);
	const int32 NewFilm = Bench.Editor.StartFilm();
	TestTrue(TEXT("New Film opens a fresh film while a draft with a title still exists"), NewFilm > Intro && NewFilm != Draft);
	const TArray<FWorldBuilderFilmClip>& Clips = Bench.Map->Mission.FilmClips;
	TestTrue(TEXT("The new film does not inherit the draft's title"), WorldBuilderFilmClips::ListFilm(Clips, NewFilm).IsEmpty());
	TestEqual(TEXT("The draft still has its title"), WorldBuilderFilmClips::ListFilm(Clips, Draft).Num(), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack27FilmsBladeKeepsMapHandlesOnCameraPathTest,
	"RTS.WorldBuilder.Attack27.FilmsBladeKeepsMapHandlesOnCameraPath", WorldBuilderAttack27FilmsPrivate::Flags)

bool FWorldBuilderAttack27FilmsBladeKeepsMapHandlesOnCameraPathTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack27FilmsPrivate;
	constexpr float ShotSeconds = 8.f;
	constexpr float Cut = ShotSeconds / 2.f;
	constexpr double EndCm = 10000.0;
	FWorldBuilderShot Shot;
	Shot.Seconds = ShotSeconds;
	Shot.To.Focus = FVector2D(EndCm, -EndCm);
	FWorldBuilderMission Mission;
	Mission.Shots.Add(Shot);
	FBench Bench(Mission);
	FWorldBuilderFilmEditor& Film = Bench.Films();
	const FWorldBuilderFilmItem First{EItem::Shot, FirstIndex};
	if (not TestTrue(TEXT("The moving shot can be cut at its midpoint"), Film.Split(First, Cut)))
	{
		return false;
	}
	const FWorldBuilderFilmItem Second = Film.GetSelected();
	const TArray<FWorldBuilderFilmHandle> Handles = WorldBuilderFilmHandles::List(Bench.Map->Mission, Film.GetFilm(), Second);
	const FVector2D AtCut = WorldBuilderShots::GetOwnView(Shot, Cut).Focus;
	const FWorldBuilderFilmHandle FirstEnd{EHandle::ShotEnd, First, AtCut};
	const FWorldBuilderFilmHandle SecondStart{EHandle::ShotStart, Second, AtCut};
	TestTrue(TEXT("The first half's map handle ends where its camera ends"), Handles.Contains(FirstEnd));
	TestTrue(TEXT("The second half's map handle starts where its camera picks up"), Handles.Contains(SecondStart));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack27FilmsEffectCornerSurvivesReopeningTest,
	"RTS.WorldBuilder.Attack27.FilmsEffectCornerSurvivesReopening", WorldBuilderAttack27FilmsPrivate::Flags)

bool FWorldBuilderAttack27FilmsEffectCornerSurvivesReopeningTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack27FilmsPrivate;
	for (const int32 Components : {WorldBuilderLimits::SmallMapComponents, WorldBuilderLimits::LargeMapComponents})
	{
		FBench Bench(FWorldBuilderMission(), Components);
		FWorldBuilderFilmEditor& Film = Bench.Films();
		FWorldBuilderFilmClip Effect;
		Effect.Track = EWorldBuilderFilmTrack::World;
		Effect.Effect = EWorldBuilderFilmEffect::Explosion;
		if (not TestTrue(TEXT("The explosion can be added to a film with one shot"),
			Film.AddShot(FWorldBuilderView()) && Film.AddClip(Effect, FilmStart)))
		{
			continue;
		}
		const double Half = Bench.Map->Header.GetHalfExtentCm();
		const FVector2D Corner(Half, -Half);
		const FWorldBuilderFilmHandle Handle{EHandle::Effect, Film.GetSelected(), Effect.Position};
		constexpr bool bIsFinal = true;
		WorldBuilderFilmHandles::Move(Film, Handle, Corner, Half, bIsFinal);
		const FVector2D Shown = Bench.Map->Mission.FilmClips[FirstIndex].Position;
		const TSharedPtr<FWorldBuilderDocument> Loaded = Reopen(*Bench.Map);
		if (not TestTrue(TEXT("The map reopens with its explosion"), Loaded.IsValid() && Loaded->Mission.FilmClips.Num() == 1))
		{
			continue;
		}
		TestTrue(FString::Printf(TEXT("The explosion stays where the editor put it at the corner of a %d-component map"), Components),
			Loaded->Mission.FilmClips[FirstIndex].Position.Equals(Shown));
	}
	return true;
}

#endif
