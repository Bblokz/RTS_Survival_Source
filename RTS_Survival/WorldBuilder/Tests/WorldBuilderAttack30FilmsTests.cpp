// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "RTS_Survival/GameUI/CameraTour/CameraTourMath.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderFilmList.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderFilms.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderMatchFilm.h"

namespace WorldBuilderAttack30FilmsPrivate
{
	using namespace WorldBuilderFilmLimits;

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr int32 Intro = WorldBuilderFilmList::Intro;
	constexpr float HardCut = 0.f;
	constexpr float GroundZ = 0.f;

	TSharedRef<FWorldBuilderDocument> MakeMap()
	{
		const TSharedRef<FWorldBuilderDocument> Map =
			FWorldBuilderDocument::MakeNew(TEXT("Cutting Room Limits"), TEXT("Test"), WorldBuilderLimits::LargeMapComponents);
		Map->Header.Type = EWorldBuilderMapType::Mission;
		return Map;
	}

	FWorldBuilderFilm MakeFlight(const FWorldBuilderMission& Mission, const int32 Number = Intro)
	{
		return FWorldBuilderMatchFilm::MakeFlight(Mission, Number, [](const FVector2D&) { return GroundZ; });
	}

	TSharedPtr<FWorldBuilderDocument> Reopen(const TArray<uint8>& Bytes)
	{
		FText Error;
		return FWorldBuilderDocument::FromBytes(Bytes, Error);
	}

	TSharedRef<FWorldBuilderDocument> MakeFullFilm()
	{
		const TSharedRef<FWorldBuilderDocument> Map = MakeMap();
		FWorldBuilderShot Shot;
		Shot.Seconds = WorldBuilderShotLimits::MaxSeconds;
		Shot.Caption = FString::ChrN(WorldBuilderShotLimits::MaxCaptionLength, TEXT('S'));
		Map->Mission.Shots.Init(Shot, WorldBuilderShotLimits::MaxShots);
		FWorldBuilderFilmMarker Marker;
		Marker.Note = FString::ChrN(MaxNoteLength, TEXT('F'));
		Map->Mission.FilmMarkers.Init(Marker, MaxMarkers);
		return Map;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack30FilmsRepeatedPathSharesFogRevealTest,
	"RTS.WorldBuilder.Attack30.FilmsRepeatedPathSharesFogReveal", WorldBuilderAttack30FilmsPrivate::Flags)

bool FWorldBuilderAttack30FilmsRepeatedPathSharesFogRevealTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack30FilmsPrivate;
	const TSharedRef<FWorldBuilderDocument> Map = MakeFullFilm();
	const double Edge = Map->Header.GetHalfExtentCm();
	for (FWorldBuilderShot& Shot : Map->Mission.Shots)
	{
		Shot.From.Focus.X = -Edge;
		Shot.From.DistanceCm = WorldBuilderShotLimits::MinDistanceCm;
		Shot.To = Shot.From;
		Shot.To.Focus.X = Edge;
		Shot.BlendSeconds = HardCut;
	}
	const TSharedPtr<FWorldBuilderDocument> Loaded = Reopen(Map->ToBytes());
	if (not TestTrue(TEXT("All passes over the map survive opening"),
		Loaded.IsValid() && Loaded->Mission.Shots.Num() == WorldBuilderShotLimits::MaxShots))
	{
		return false;
	}
	const FWorldBuilderFilm Film = MakeFlight(Loaded->Mission);
	const TArray<FCameraTourReveal> Reveals = FCameraTourMath::GetReveals(Film.Shots);
	TSet<FVector2D> Places;
	for (const FCameraTourReveal& Reveal : Reveals)
	{
		Places.Add(FVector2D(Reveal.Centre));
	}
	TestTrue(TEXT("The repeated flyover still reveals both ends of the route"),
		Places.Contains(FVector2D(-Edge, 0.0)) && Places.Contains(FVector2D(Edge, 0.0)));
	TestEqual(TEXT("The repeated flyover does not request another fog actor for an identical reveal"), Reveals.Num(), Places.Num());
	return true;
}

#endif
