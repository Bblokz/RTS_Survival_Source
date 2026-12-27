// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "RTS_Survival/GameUI/CameraTour/CameraTourMath.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderFilmList.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderFilmTimeline.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderHistory.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderMissionEditor.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderFilms.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderMatchFilm.h"

namespace WorldBuilderAttack31FilmsPrivate
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr int32 Intro = WorldBuilderFilmList::Intro;
	constexpr float StartSeconds = 0.f;
	constexpr float ShotSeconds = 4.f;
	constexpr float Half = 0.5f;

	TSharedRef<FWorldBuilderDocument> MakeMap()
	{
		const TSharedRef<FWorldBuilderDocument> Map = FWorldBuilderDocument::MakeNew(TEXT("Film edits"), TEXT("Test"),
			WorldBuilderLimits::SmallMapComponents);
		Map->Header.Type = EWorldBuilderMapType::Mission;
		return Map;
	}

	FWorldBuilderShot MakeShot(const FVector2D& From, const FVector2D& To, const float BlendSeconds)
	{
		FWorldBuilderShot Shot;
		Shot.From.Focus = From;
		Shot.From.DistanceCm = WorldBuilderShotLimits::MinDistanceCm;
		Shot.To = Shot.From;
		Shot.To.Focus = To;
		Shot.Seconds = ShotSeconds;
		Shot.BlendSeconds = BlendSeconds;
		return Shot;
	}

	bool HasVisionAt(const TArray<FCameraTourReveal>& Reveals, const FVector& Place)
	{
		return Reveals.ContainsByPredicate([&Place](const FCameraTourReveal& Reveal)
		{
			return FVector::Dist2D(Place, Reveal.Centre) <= Reveal.Radius;
		});
	}

	void SetShotLength(FWorldBuilderFilmEditor& Film, const float Seconds)
	{
		Film.EditShot(FText::FromString(TEXT("Length")), [Seconds](FWorldBuilderShot& Shot)
		{
			Shot.Seconds = Seconds;
		});
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack31FilmsFogFollowsMovingBlendTest,
	"RTS.WorldBuilder.Attack31.FilmsFogFollowsMovingBlend", WorldBuilderAttack31FilmsPrivate::Flags)

bool FWorldBuilderAttack31FilmsFogFollowsMovingBlendTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack31FilmsPrivate;
	constexpr double CornerCm = 20000.0;
	constexpr float FlatGroundZ = 0.f;
	constexpr float HardCut = 0.f;
	const FVector2D FirstView(-CornerCm, -CornerCm);
	const FVector2D NextStart(CornerCm, -CornerCm);
	const FVector2D NextEnd(CornerCm, CornerCm);
	const TSharedRef<FWorldBuilderDocument> Map = MakeMap();
	Map->Mission.Shots = {MakeShot(FirstView, FirstView, HardCut), MakeShot(NextStart, NextEnd, ShotSeconds)};
	FText Error;
	const TSharedPtr<FWorldBuilderDocument> Reopened = FWorldBuilderDocument::FromBytes(Map->ToBytes(), Error);
	if (not TestTrue(TEXT("The two camera shots survive saving and opening"),
		Reopened.IsValid() && Reopened->Mission.Shots.Num() == Map->Mission.Shots.Num()))
	{
		return false;
	}
	const FWorldBuilderFilm Film = FWorldBuilderMatchFilm::MakeFlight(Reopened->Mission, Intro,
		[](const FVector2D&) { return static_cast<double>(FlatGroundZ); });
	const TArray<FCameraTourReveal> Reveals = FCameraTourMath::GetReveals(Film.Shots);
	const FCameraTourPose PlayerView;
	const FMissionCameraTourSettings Settings;
	const float SampleSeconds = ShotSeconds + ShotSeconds * Half;
	const FCameraTourPose DuringBlend = FCameraTourMath::GetTourPose(Film.Shots, Settings.ReturnSeconds, PlayerView,
		FlatGroundZ, SampleSeconds);
	TestTrue(TEXT("The two ends of the film have vision"), HasVisionAt(Reveals, FVector(FirstView, FlatGroundZ))
		&& HasVisionAt(Reveals, FVector(NextEnd, FlatGroundZ)));
	TestTrue(TEXT("The ground in the middle of the picture is revealed while blending into a moving shot"),
		HasVisionAt(Reveals, DuringBlend.Focus));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack31FilmsUndoKeepsTheEditedShotTest,
	"RTS.WorldBuilder.Attack31.FilmsUndoKeepsTheEditedShot", WorldBuilderAttack31FilmsPrivate::Flags)

bool FWorldBuilderAttack31FilmsUndoKeepsTheEditedShotTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack31FilmsPrivate;
	const float OriginalSeconds = FWorldBuilderShot().Seconds;
	constexpr float ShortSeconds = 3.f;
	constexpr int32 BothShots = 2;
	constexpr int32 OneShot = 1;
	const TSharedRef<FWorldBuilderDocument> Map = MakeMap();
	const UWorldBuilderCatalog& Catalog = *NewObject<UWorldBuilderCatalog>(GetTransientPackage());
	FWorldBuilderHistory History;
	FWorldBuilderMissionEditor Editor;
	Editor.Begin(*Map, Catalog, [&History](FWorldBuilderEdit&& Edit)
	{
		History.Add(MoveTemp(Edit));
	});
	FWorldBuilderFilmEditor& Film = Editor.GetFilms();
	if (not TestTrue(TEXT("The player can duplicate a camera shot"), Film.AddShot({}) && Film.DuplicateSelected()))
	{
		return false;
	}
	const FWorldBuilderFilmItem Duplicate = Film.GetSelected();
	SetShotLength(Film, ShortSeconds);
	SetShotLength(Film, OriginalSeconds);
	Editor.FinishEdit();
	const FWorldBuilderEdit* const Edit = History.Undo(*Map, Map->Terrain);
	const TArray<FWorldBuilderShot>& Shots = Map->Mission.Shots;
	if (not TestTrue(TEXT("Undo restores the shorter length of just the second shot"), Edit && Shots.Num() == BothShots
		&& Shots.Last().Seconds == ShortSeconds && Shots[0].Seconds == OriginalSeconds))
	{
		return false;
	}
	Editor.CheckSelection(Edit->MissionAfter.GetPtrOrNull());
	TestTrue(TEXT("Undo keeps the second shot selected after a length edit"), Film.GetSelected() == Duplicate);
	Film.DeleteSelected();
	TestTrue(TEXT("Delete removes the shot whose length was undone and leaves the original shot"),
		Shots.Num() == OneShot && Shots.Last().Seconds == OriginalSeconds);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack31FilmsBladeKeepsAlignedMusicMixTest,
	"RTS.WorldBuilder.Attack31.FilmsBladeKeepsAlignedMusicMix", WorldBuilderAttack31FilmsPrivate::Flags)

bool FWorldBuilderAttack31FilmsBladeKeepsAlignedMusicMixTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack31FilmsPrivate;
	using WorldBuilderFilmClips::GetLoudness;
	constexpr float MusicSeconds = 8.f;
	constexpr float LaterSample = 6.f;
	constexpr float GainTolerance = 0.001f;
	FWorldBuilderMission Mission;
	FWorldBuilderFilmClip Song;
	Song.Track = EWorldBuilderFilmTrack::Music;
	Song.Start = StartSeconds;
	Song.Seconds = MusicSeconds;
	Song.SoundId = TEXT("Outgoing");
	const FWorldBuilderFilmItem Outgoing = WorldBuilderFilmTimeline::AddClip(Mission, Song);
	Song.SoundId = TEXT("Incoming");
	const FWorldBuilderFilmItem Incoming = WorldBuilderFilmTimeline::AddClip(Mission, Song);
	const float OutgoingBefore = GetLoudness(Mission.FilmClips, Outgoing.Index, LaterSample);
	const float IncomingBefore = GetLoudness(Mission.FilmClips, Incoming.Index, LaterSample);
	if (not TestTrue(TEXT("The aligned music pieces crossfade from the first song into the second"),
		OutgoingBefore > 0.f && IncomingBefore > OutgoingBefore))
	{
		return false;
	}
	const FWorldBuilderFilmItem Tail = WorldBuilderFilmTimeline::Split(Mission, Outgoing, MusicSeconds * Half);
	if (not TestTrue(TEXT("The blade splits the first song halfway through the overlap"), Tail.GetIsSet()))
	{
		return false;
	}
	TestEqual(TEXT("The first song continues fading out after the blade cut"),
		GetLoudness(Mission.FilmClips, Tail.Index, LaterSample), OutgoingBefore, GainTolerance);
	TestEqual(TEXT("The second song keeps fading in after the other song is cut"),
		GetLoudness(Mission.FilmClips, Incoming.Index, LaterSample), IncomingBefore, GainTolerance);
	return true;
}

#endif
