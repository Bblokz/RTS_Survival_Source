// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Engine/World.h"
#include "RTS_Survival/GameUI/CameraTour/CameraTourMath.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderFilmList.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderMissionEditor.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderValidation.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderFilms.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderFilmShow.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderMatchFilm.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderTerrain.h"

namespace WorldBuilderAttack29FilmsPrivate
{
	using EField = EWorldBuilderField;
	using EKind = EWorldBuilderStatementKind;
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr int32 Intro = WorldBuilderFilmList::Intro;
	constexpr int32 Flight = Intro + 1;
	constexpr int32 First = 0;
	constexpr float FilmStart = 0.f;
	constexpr float ShotSeconds = 8.f;
	constexpr float HardCut = 0.f;
	constexpr float GroundZ = 0.f;
	constexpr float Half = 0.5f;

	struct FBench
	{
		FBench()
			: Map(FWorldBuilderDocument::MakeNew(TEXT("Cutting Room Seams"), TEXT("Test"), WorldBuilderLimits::SmallMapComponents))
			, Catalog(*NewObject<UWorldBuilderCatalog>(GetTransientPackage()))
		{
			Map->Header.Type = EWorldBuilderMapType::Mission;
			Editor.Begin(*Map, Catalog, [](FWorldBuilderEdit&&) {});
			Editor.GetTriggers().UseClipboard(MakeShared<FWorldBuilderTriggerClipboard>(), Map);
		}

		TSharedRef<FWorldBuilderDocument> Map;
		const UWorldBuilderCatalog& Catalog;
		FWorldBuilderMissionEditor Editor;
	};

	FWorldBuilderShot MakeShot(const double FromX, const double ToX, const int32 Number = Intro)
	{
		FWorldBuilderShot Shot;
		Shot.From.Focus.X = FromX;
		Shot.From.DistanceCm = WorldBuilderShotLimits::MinDistanceCm;
		Shot.To = Shot.From;
		Shot.To.Focus.X = ToX;
		Shot.Flight = Number;
		Shot.Seconds = ShotSeconds;
		Shot.BlendSeconds = HardCut;
		return Shot;
	}

	FWorldBuilderFilm MakeFlatFlight(const FWorldBuilderMission& Mission, const int32 Number = Intro)
	{
		return FWorldBuilderMatchFilm::MakeFlight(Mission, Number, [](const FVector2D&) { return GroundZ; });
	}

	bool IsRevealed(const TArray<FCameraTourReveal>& Reveals, const FVector2D& Place)
	{
		return Reveals.ContainsByPredicate([&Place](const FCameraTourReveal& Bubble)
		{
			return FVector2D::DistSquared(Place, FVector2D(Bubble.Centre)) <= FMath::Square(static_cast<double>(Bubble.Radius));
		});
	}

	void RaiseRidge(UWorldBuilderTerrain& Ground)
	{
		constexpr int32 WorldQuadsX = 6000;
		constexpr int32 WorldQuadsY = 2;
		constexpr int32 RidgeFromX = 2000;
		constexpr int32 RidgeToX = 2500;
		constexpr float RidgeZ = 2500.f;
		FWorldBuilderTerrainData& Data = Ground.GetMutableData();
		Data.Initialise(FIntPoint(WorldQuadsX, WorldQuadsY), {TEXT("Ground")});
		for (int32 VertexX = RidgeFromX; VertexX <= RidgeToX; ++VertexX)
		{
			Data.SetHeight(VertexX, First, RidgeZ);
		}
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack29FilmsFlagDraftHasItsOwnSlotTest,
	"RTS.WorldBuilder.Attack29.FilmsFlagDraftHasItsOwnSlot", WorldBuilderAttack29FilmsPrivate::Flags)

bool FWorldBuilderAttack29FilmsFlagDraftHasItsOwnSlotTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack29FilmsPrivate;
	FBench DraftBench;
	const int32 Draft = DraftBench.Editor.StartFilm();
	if (not TestTrue(TEXT("A draft can have a flag before it has any shots"),
		Draft > Intro && DraftBench.Editor.GetFilms().AddMarker(EWorldBuilderMarkerColor::Red)))
	{
		return false;
	}
	FText Error;
	const TSharedPtr<FWorldBuilderDocument> Reopened = FWorldBuilderDocument::FromBytes(DraftBench.Map->ToBytes(), Error);
	const bool bHasFlag = Reopened.IsValid() && Reopened->Mission.FilmMarkers.ContainsByPredicate([Draft](const FWorldBuilderFilmMarker& Marker)
	{
		return Marker.Film == Draft;
	});
	if (not TestTrue(TEXT("The draft's flag survives saving and opening"), bHasFlag))
	{
		return false;
	}
	FWorldBuilderMissionEditor ReopenedEditor;
	ReopenedEditor.Begin(*Reopened, DraftBench.Catalog, [](FWorldBuilderEdit&&) {});
	const int32 NewFilm = ReopenedEditor.StartFilm();
	TestTrue(TEXT("New Film opens a fresh timeline without taking over the saved flag"), NewFilm > Intro && NewFilm != Draft);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack29FilmsPastedTriggerDoesNotPlayReplacementTest,
	"RTS.WorldBuilder.Attack29.FilmsPastedTriggerDoesNotPlayReplacement", WorldBuilderAttack29FilmsPrivate::Flags)

bool FWorldBuilderAttack29FilmsPastedTriggerDoesNotPlayReplacementTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack29FilmsPrivate;
	FBench Bench;
	FWorldBuilderFilmEditor& Films = Bench.Editor.GetFilms();
	FWorldBuilderTriggerEditor& Triggers = Bench.Editor.GetTriggers();
	const int32 OldFilm = Bench.Editor.StartFilm();
	if (not TestTrue(TEXT("The player can create a film and an action that plays it"),
		OldFilm > Intro && Films.AddShot(FWorldBuilderView()) && Triggers.AddTrigger() && Triggers.AddStatement(EKind::FlyCamera)))
	{
		return false;
	}
	const FWorldBuilderStatement* const OldAction = Triggers.GetStatement();
	if (not TestTrue(TEXT("The original action plays the original film"), OldAction && OldAction->GetKey(EField::Film) == OldFilm))
	{
		return false;
	}
	Triggers.SelectTrigger(Triggers.GetSelectedTrigger());
	if (not TestTrue(TEXT("The trigger can be cut to the clipboard"), Triggers.Cut()))
	{
		return false;
	}
	Films.Select(FWorldBuilderFilmItem(EWorldBuilderFilmItem::Shot, First));
	Films.DeleteSelected();
	if (not TestTrue(TEXT("The original film has lost its last shot"), Bench.Map->Mission.Shots.IsEmpty()))
	{
		return false;
	}
	const int32 Replacement = Bench.Editor.StartFilm();
	if (not TestTrue(TEXT("The player can create a replacement film and paste the old trigger"),
		Replacement > Intro && Films.AddShot(FWorldBuilderView()) && Triggers.Paste()))
	{
		return false;
	}
	const FWorldBuilderTrigger* const Pasted = Triggers.GetTrigger();
	if (not TestTrue(TEXT("The pasted trigger still contains its Fly the camera action"),
		Pasted && Pasted->Actions.IsValidIndex(First) && Pasted->Actions[First].Kind == EKind::FlyCamera))
	{
		return false;
	}
	const int32 Target = Pasted->Actions[First].GetKey(EField::Film);
	TestTrue(TEXT("The pasted action does not play an unrelated film"), not WorldBuilderFilmList::GetCanPlay(Bench.Map->Mission.Shots, Target));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack29FilmsHardCutLeavesUnseenGroundCoveredTest,
	"RTS.WorldBuilder.Attack29.FilmsHardCutLeavesUnseenGroundCovered", WorldBuilderAttack29FilmsPrivate::Flags)

bool FWorldBuilderAttack29FilmsHardCutLeavesUnseenGroundCoveredTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack29FilmsPrivate;
	constexpr double GapCm = 40000.0;
	FWorldBuilderMission Mission;
	Mission.Shots = {MakeShot(0.0, 0.0, Flight), MakeShot(GapCm, GapCm, Flight)};
	const FWorldBuilderFilm Film = MakeFlatFlight(Mission, Flight);
	const TArray<FCameraTourReveal> Reveals = FCameraTourMath::GetReveals(Film.Shots);
	TestTrue(TEXT("Both locations shown by the hard cut have their fog lifted"),
		IsRevealed(Reveals, Mission.Shots[First].From.Focus) && IsRevealed(Reveals, Mission.Shots.Last().From.Focus));
	TestTrue(TEXT("A hard cut does not lift fog halfway between two distant locations"),
		not IsRevealed(Reveals, FVector2D(GapCm * Half, 0.0)));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack29FilmsDeletedBladeHalfLeavesGroundCoveredTest,
	"RTS.WorldBuilder.Attack29.FilmsDeletedBladeHalfLeavesGroundCovered", WorldBuilderAttack29FilmsPrivate::Flags)

bool FWorldBuilderAttack29FilmsDeletedBladeHalfLeavesGroundCoveredTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack29FilmsPrivate;
	constexpr double TravelCm = 40000.0;
	FBench Bench;
	Bench.Map->Mission.Shots.Add(MakeShot(0.0, TravelCm));
	FWorldBuilderFilmEditor& Editor = Bench.Editor.GetFilms();
	const FWorldBuilderFilmItem FirstShot(EWorldBuilderFilmItem::Shot, First);
	if (not TestTrue(TEXT("The blade cuts a moving shot into two views"), Editor.Split(FirstShot, ShotSeconds * Half)))
	{
		return false;
	}
	Editor.DeleteSelected();
	if (not TestTrue(TEXT("Deleting the second half leaves the shot that ends at the cut"),
		Bench.Map->Mission.Shots.Num() == 1 && Bench.Map->Mission.Shots[First].WayEnd == Half))
	{
		return false;
	}
	const FWorldBuilderFilm Film = MakeFlatFlight(Bench.Map->Mission);
	const TArray<FCameraTourReveal> Reveals = FCameraTourMath::GetReveals(Film.Shots);
	TestTrue(TEXT("Ground at the last frame of the surviving shot is revealed"), IsRevealed(Reveals, FVector2D(TravelCm * Half, 0.0)));
	TestTrue(TEXT("The film leaves fog in place where only the deleted half would have passed"),
		not IsRevealed(Reveals, FVector2D(TravelCm, 0.0)));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack29FilmsMapCheckWarnsAboutBlockedBlendTest,
	"RTS.WorldBuilder.Attack29.FilmsMapCheckWarnsAboutBlockedBlend", WorldBuilderAttack29FilmsPrivate::Flags)

bool FWorldBuilderAttack29FilmsMapCheckWarnsAboutBlockedBlendTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack29FilmsPrivate;
	constexpr double NearX = 1000.0;
	constexpr double FarX = 5000.0;
	constexpr float Pitch = -60.f;
	constexpr float BlendSeconds = WorldBuilderShotLimits::MaxBlendSeconds;
	constexpr float FootRadiusCm = 150.f;
	FBench Bench;
	UWorldBuilderTerrain& Ground = *NewObject<UWorldBuilderTerrain>(GetTransientPackage());
	RaiseRidge(Ground);
	FWorldBuilderShot NearShot = MakeShot(NearX, NearX);
	NearShot.From.Pitch = Pitch;
	NearShot.To.Pitch = Pitch;
	FWorldBuilderShot FarShot = NearShot;
	FarShot.From.Focus.X = FarX;
	FarShot.To.Focus.X = FarX;
	FarShot.BlendSeconds = BlendSeconds;
	Bench.Map->Mission.Shots = {NearShot, FarShot};
	const FWorldBuilderFilm Film = FWorldBuilderMatchFilm::MakeFlight(Bench.Map->Mission, Intro, [&Ground](const FVector2D& Place)
	{
		return Ground.GetGroundZ(FVector(Place, GroundZ));
	});
	const FCameraTourPose Pose = FCameraTourMath::GetTourPose(Film.Shots, FMissionCameraTourSettings().ReturnSeconds,
		FCameraTourPose(), GroundZ, ShotSeconds + BlendSeconds * Half);
	const FVector Eye = Pose.Focus - FRotator(Pitch, Pose.Yaw, 0.0).Vector() * Pose.ArmLength;
	TestTrue(TEXT("The camera's path between the clear shots goes into the ridge in the match"), Eye.Z < Ground.GetGroundZ(Eye));
	const auto GetFoot = [](const FName) { return FWorldBuilderFoot(FootRadiusCm); };
	const TArray<FWorldBuilderIssue> Issues = WorldBuilderValidation::Check(*Bench.Map, Ground, Bench.Catalog, GetFoot);
	const bool bWarnsAboutHill = Issues.ContainsByPredicate([](const FWorldBuilderIssue& Issue)
	{
		return Issue.Text.ToString().Contains(TEXT("camera goes through a hill"), ESearchCase::CaseSensitive);
	});
	TestTrue(TEXT("Check map warns that the camera goes through a hill during the blend"), bWarnsAboutHill);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack29FilmsShortCaptionMatchesPreviewTest,
	"RTS.WorldBuilder.Attack29.FilmsShortCaptionMatchesPreview", WorldBuilderAttack29FilmsPrivate::Flags)

bool FWorldBuilderAttack29FilmsShortCaptionMatchesPreviewTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack29FilmsPrivate;
	constexpr float DuringCaption = 0.43f;
	constexpr float ReadableOpacity = Half;
	FWorldBuilderShot Shot = MakeShot(0.0, 0.0);
	Shot.Seconds = WorldBuilderShotLimits::MinSeconds;
	Shot.Caption = TEXT("Bridge");
	const TArray<FWorldBuilderFilmClip> Preview = WorldBuilderFilmClips::MakeCaptions({Shot});
	if (not TestTrue(TEXT("The cutting room shows the short shot's caption clearly"),
		Preview.IsValidIndex(First) && WorldBuilderFilmClips::GetShown(Preview[First], DuringCaption) >= ReadableOpacity))
	{
		return false;
	}
	FWorldBuilderMission Mission;
	Mission.Shots.Add(Shot);
	const FWorldBuilderFilm Film = MakeFlatFlight(Mission);
	if (not TestTrue(TEXT("The match tour receives that same caption"), Film.Shots.IsValidIndex(First)
		&& Film.Shots[First].Title.ToString().Equals(Shot.Caption, ESearchCase::CaseSensitive)))
	{
		return false;
	}
	TestTrue(TEXT("The match also shows the shot's caption clearly at that frame"),
		FCameraTourMath::GetCaptionShown(DuringCaption, Film.Shots[First].Seconds) >= ReadableOpacity);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack29FilmsLateFireKeepsItsTimelineEndTest,
	"RTS.WorldBuilder.Attack29.FilmsLateFireKeepsItsTimelineEnd", WorldBuilderAttack29FilmsPrivate::Flags)

bool FWorldBuilderAttack29FilmsLateFireKeepsItsTimelineEndTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack29FilmsPrivate;
	constexpr float FireStart = 0.25f;
	constexpr float FireLength = 0.75f;
	constexpr float LateFrame = 0.5f;
	constexpr bool bPlaying = true;
	FWorldBuilderMission Mission;
	Mission.Shots.Add(MakeShot(0.0, 0.0, Flight));
	FWorldBuilderFilmClip& Fire = Mission.FilmClips.AddDefaulted_GetRef();
	Fire.Film = Flight;
	Fire.Track = EWorldBuilderFilmTrack::World;
	Fire.Effect = EWorldBuilderFilmEffect::Fire;
	Fire.Start = FireStart;
	Fire.Seconds = FireLength;
	const FWorldBuilderFilm Film = MakeFlatFlight(Mission, Flight);
	UWorld& World = *NewObject<UWorld>(GetTransientPackage());
	World.bAllowAudioPlayback = false;
	UWorldBuilderFilmShow& Show = *NewObject<UWorldBuilderFilmShow>(&World);
	TArray<float> FireDurations;
	FWorldBuilderFilmStage Stage;
	Stage.ShowEffect = [&FireDurations](const FWorldBuilderFilmClip& Effect) { FireDurations.Add(Effect.Seconds); };
	Show.Begin(World, Film.Clips, Film.OwnSounds, Film.ShotSeconds, MoveTemp(Stage));
	Show.ShowAt(FilmStart, bPlaying);
	Show.ShowAt(LateFrame, bPlaying);
	Show.End(FilmStart);
	if (not TestTrue(TEXT("The fire starts once when the first frame inside its interval arrives"), FireDurations.Num() == 1))
	{
		return false;
	}
	TestEqual(TEXT("A late frame still lets the fire end at its marked time"), LateFrame + FireDurations[First], Fire.GetEnd());
	return true;
}

#endif
