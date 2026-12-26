// Copyright (C) Bas Blokzijl - All rights reserved.

// Steps of the automatic builder test for the cutting room: search, pieces of every kind, the blade, playing in the small picture and
// on the whole screen, and what is left behind when it closes. The play test shows the same film in a match.

#include "WorldBuilderEditorTestSubsystem.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "Engine/LocalPlayer.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderController.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderEditor.h"
#include "RTS_Survival/WorldBuilder/UI/W_WorldBuilder.h"
#include "RTS_Survival/WorldBuilder/UI/W_WorldBuilderCuttingRoom.h"
#include "WorldBuilderEditorTestPlaces.h"

namespace WorldBuilderEditorCuttingRoomStepsPrivate
{
	constexpr float TitleStart = 0.5f;
	constexpr float SoundStart = 1.f;
	constexpr float LightStart = 2.f;
	constexpr float ExplosionStart = 3.f;
	constexpr float FogStart = 5.f;
	constexpr float PlayFrom = 0.8f;
	const TCHAR* const TitleText = TEXT("The *last* bridge & <the> river");

	/** @return The first line of the list that a search finds in a row, or INDEX_NONE. */
	int32 FindLine(UW_WorldBuilderCuttingRoom& Room, const TCHAR* const Text, const EWorldBuilderFilmTrack Track)
	{
		Room.ShowTrack(Track);
		Room.SearchLibrary(Text);
		const int32 Line = Room.GetFound().IsEmpty() ? INDEX_NONE : Room.GetFound()[0];
		Room.SearchLibrary(FString());
		Room.ShowTrack({});
		return Line;
	}

	bool GetHasWholeScreen(const UWorld& World)
	{
		const ULocalPlayer* const Player = World.GetFirstLocalPlayerFromController();
		return IsValid(Player) && Player->Origin == FVector2D::ZeroVector && Player->Size == FVector2D::UnitVector;
	}

	AWorldBuilderController& GetController(const UWorld& World)
	{
		return *World.GetFirstPlayerController<AWorldBuilderController>();
	}
}

void UWorldBuilderEditorTestSubsystem::AddCuttingRoomSteps()
{
	constexpr bool bPicture = true;
	M_Steps.Add({TEXT("cutting_room_library"), [this] { StepRoomLibrary(); }, false});
	M_Steps.Add({TEXT("15f1_cutting_room"), [this] { StepRoomPieces(); }, bPicture});
	M_Steps.Add({TEXT("cutting_room_cuts"), [this] { StepRoomCuts(); }, false});
	const auto ShowSettings = [this](const TCHAR* const Picture, const FWorldBuilderFilmItem& Item)
	{
		M_Steps.Add({Picture, [this, Item]
		{
			M_Editor->GetMission().GetFilms().Select(Item);
			Check(M_Widget->GetCuttingRoom()->GetHasSelection(), TEXT("piece_is_chosen"));
		}, bPicture});
	};
	constexpr int32 Title = 0;
	constexpr int32 Siren = 3;
	constexpr int32 Explosion = 5;
	ShowSettings(TEXT("15f1a_shot"), {EWorldBuilderFilmItem::Shot, 0});
	ShowSettings(TEXT("15f1b_title"), {EWorldBuilderFilmItem::Clip, Title});
	ShowSettings(TEXT("15f1c_sound"), {EWorldBuilderFilmItem::Clip, Siren});
	ShowSettings(TEXT("15f1d_explosion"), {EWorldBuilderFilmItem::Clip, Explosion});
	M_Steps.Add({TEXT("nothing_chosen"), [this] { M_Editor->GetMission().GetFilms().ClearSelection(); }, false});
	M_Steps.Add({TEXT("15f2_search"), [this]
	{
		M_Widget->GetCuttingRoom()->SearchLibrary(TEXT("explosion"));
	}, bPicture});
	AddOwnSoundSteps();
	M_Steps.Add({TEXT("15f3_films"), [this]
	{
		M_Widget->GetCuttingRoom()->SearchLibrary(FString());
		M_Widget->GetCuttingRoom()->OpenFilmList();
		Check(M_Widget->GetCuttingRoom()->GetIsPopupOpen(), TEXT("list_of_films_opens"));
	}, bPicture});
	M_Steps.Add({TEXT("15f4_film_plays"), [this] { StepRoomPlays(); }, bPicture});
	M_Steps.Add({TEXT("cutting_room_stops"), [this] { StepRoomStops(); }, false});
	M_Steps.Add({TEXT("15f5_whole_screen"), [this] { StepRoomWholeScreen(); }, bPicture});
	M_Steps.Add({TEXT("cutting_room_back"), [this]
	{
		using namespace WorldBuilderEditorCuttingRoomStepsPrivate;
		// A film begins a tick after the click.
		AWorldBuilderController& Controller = GetController(*GetWorld());
		Check(Controller.GetIsShowingShots() && GetHasWholeScreen(*GetWorld()), TEXT("film_gets_the_whole_screen"));
		Controller.ShowShots({});
	}, false});
	M_Steps.Add({TEXT("cutting_room_other_tool"), [this]
	{
		Check(IsValid(M_Widget->GetCuttingRoom()), TEXT("cutting_room_is_back_after_the_whole_screen"));
		M_Editor->GetSettings().Tool = EWorldBuilderTool::Objects;
		M_Editor->ApplySettings();
	}, false});
	M_Steps.Add({TEXT("cutting_room_closes"), [this] { StepRoomCloses(); }, false});
}

void UWorldBuilderEditorTestSubsystem::StepRoomLibrary()
{
	using namespace WorldBuilderEditorCuttingRoomStepsPrivate;
	UW_WorldBuilderCuttingRoom* const Room = M_Widget->GetCuttingRoom();
	Check(IsValid(Room), TEXT("films_tool_opens_the_cutting_room"));
	if (not IsValid(Room))
	{
		return;
	}
	for (uint8 Track = 0; Track < static_cast<uint8>(EWorldBuilderFilmTrack::Count); ++Track)
	{
		Room->ShowTrack(static_cast<EWorldBuilderFilmTrack>(Track));
		Check(not Room->GetFound().IsEmpty(), TEXT("every_row_has_lines"), FString::FromInt(Track));
	}
	Room->ShowTrack({});
	Check(Room->GetFound().Num() == Room->GetLibrary().Num(), TEXT("list_shows_everything"));
	Room->SearchLibrary(TEXT("EXPLOSION"));
	const TArray<int32>& Found = Room->GetFound();
	const bool bHasEffect = Found.ContainsByPredicate([Room](const int32 Line)
	{
		return Room->GetLibrary()[Line].Clip.Effect == EWorldBuilderFilmEffect::Explosion
			&& Room->GetLibrary()[Line].Track == EWorldBuilderFilmTrack::World;
	});
	const bool bHasSound = Found.ContainsByPredicate([Room](const int32 Line)
	{
		return Room->GetLibrary()[Line].Track == EWorldBuilderFilmTrack::Sound;
	});
	Check(bHasEffect && bHasSound, TEXT("search_finds_explosions_and_their_sounds"), FString::FromInt(Found.Num()));
	Room->SearchLibrary(TEXT("no such thing in the list"));
	Check(Room->GetFound().IsEmpty(), TEXT("search_can_find_nothing"));
	Room->SearchLibrary(FString());
}

void UWorldBuilderEditorTestSubsystem::StepRoomPieces()
{
	using namespace WorldBuilderEditorCuttingRoomStepsPrivate;
	UW_WorldBuilderCuttingRoom& Room = *M_Widget->GetCuttingRoom();
	FWorldBuilderFilmEditor& Films = M_Editor->GetMission().GetFilms();
	const FWorldBuilderMission& Now = M_Editor->GetDocument()->Mission;
	Films.SetHasMagnet(false);
	Check(Room.AddLibraryItem(FindLine(Room, TEXT("large title"), EWorldBuilderFilmTrack::Title), TitleStart), TEXT("add_title"));
	Films.EditClip(FText::GetEmpty(), [](FWorldBuilderFilmClip& Clip) { Clip.Text = TitleText; });
	Check(Room.AddLibraryItem(FindLine(Room, TEXT(""), EWorldBuilderFilmTrack::Music), 0.f), TEXT("add_music"));
	Check(Room.AddLibraryItem(FindLine(Room, TEXT(""), EWorldBuilderFilmTrack::Voice), SoundStart), TEXT("add_voice"));
	Check(Room.AddLibraryItem(FindLine(Room, TEXT("siren"), EWorldBuilderFilmTrack::Sound), SoundStart), TEXT("add_sound"));
	const int32 Dawn = FindLine(Room, TEXT("dawn"), EWorldBuilderFilmTrack::World);
	Check(Room.AddLibraryItem(Dawn, LightStart), TEXT("add_light"));
	Check(Now.FilmClips.Last().SunBrightness == Room.GetLibrary()[Dawn].Clip.SunBrightness
	      && Now.FilmClips.Last().SunHeight == Room.GetLibrary()[Dawn].Clip.SunHeight, TEXT("light_is_that_of_the_list"));
	Check(Room.AddLibraryItem(FindLine(Room, TEXT("medium explosion"), EWorldBuilderFilmTrack::World), ExplosionStart), TEXT("add_explosion"));
	Films.EditClip(FText::GetEmpty(), [](FWorldBuilderFilmClip& Clip) { Clip.Position = WorldBuilderEditorTestPlaces::BuildingPlace; });
	Check(Room.AddLibraryItem(FindLine(Room, TEXT("thin mist"), EWorldBuilderFilmTrack::World), FogStart), TEXT("add_fog"));
	constexpr int32 Pieces = 7;
	Check(Now.FilmClips.Num() == Pieces && Now.FilmClips[0].Text.Equals(TitleText), TEXT("pieces_are_in_the_map"),
	      FString::FromInt(Now.FilmClips.Num()));
	Room.JumpTo(LightStart);
	Room.AddFlag();
	Check(Now.FilmMarkers.Num() == 1 && Now.FilmMarkers[0].Seconds == LightStart, TEXT("flag_at_the_playhead"));
	Films.SetHasMagnet(true);
}

void UWorldBuilderEditorTestSubsystem::StepRoomCuts()
{
	using namespace WorldBuilderEditorCuttingRoomStepsPrivate;
	UW_WorldBuilderCuttingRoom& Room = *M_Widget->GetCuttingRoom();
	FWorldBuilderFilmEditor& Films = M_Editor->GetMission().GetFilms();
	const FWorldBuilderMission& Now = M_Editor->GetDocument()->Mission;
	const FWorldBuilderMission Before = Now;
	const float Seconds = Films.GetFilmSeconds();
	Films.ClearSelection();
	Room.JumpTo(LightStart);
	Room.SplitAtPlayhead();
	Check(Now.Shots.Num() == Before.Shots.Num() + 1 && FMath::IsNearlyEqual(Films.GetFilmSeconds(), Seconds, KINDA_SMALL_NUMBER),
	      TEXT("blade_cuts_the_shot_and_keeps_the_length"));
	Check(Now.Shots.IsValidIndex(1) && Now.Shots[1].BlendSeconds == 0.f, TEXT("blade_makes_a_hard_cut"));
	M_Editor->Undo();
	Check(Now == Before, TEXT("undo_blade"));
	Films.Select({EWorldBuilderFilmItem::Clip, 1});
	Room.DuplicateSelected();
	Check(Now.FilmClips.Num() == Before.FilmClips.Num() + 1, TEXT("copy_a_piece"));
	Room.DeleteSelected();
	Check(Now.FilmClips.Num() == Before.FilmClips.Num(), TEXT("delete_a_piece"));
	M_Editor->Undo();
	M_Editor->Undo();
	Check(Now == Before, TEXT("undo_pieces"));
	Room.AddShotFromView();
	Check(Now.Shots.Num() == Before.Shots.Num() + 1, TEXT("new_shot_from_the_picture"));
	M_Editor->Undo();
	Room.HandleEscape();
}

void UWorldBuilderEditorTestSubsystem::StepRoomPlays()
{
	using namespace WorldBuilderEditorCuttingRoomStepsPrivate;
	UW_WorldBuilderCuttingRoom& Room = *M_Widget->GetCuttingRoom();
	Room.ClosePopup();
	Check(not Room.GetIsPopupOpen(), TEXT("list_of_films_closes"));
	Room.JumpTo(PlayFrom);
	Room.TogglePlay();
	Check(Room.GetIsPlaying(), TEXT("film_plays_in_the_picture"));
}

void UWorldBuilderEditorTestSubsystem::StepRoomStops()
{
	using namespace WorldBuilderEditorCuttingRoomStepsPrivate;
	UW_WorldBuilderCuttingRoom& Room = *M_Widget->GetCuttingRoom();
	const float Playhead = M_Editor->GetMission().GetFilms().GetPlayhead();
	Check(Playhead > PlayFrom, TEXT("playhead_moves"), FString::SanitizeFloat(Playhead));
	Room.StopPlaying();
	Check(not Room.GetIsPlaying(), TEXT("film_stops"));
	Room.JumpToEnd();
	Room.JumpToStart();
	Check(M_Editor->GetMission().GetFilms().GetPlayhead() == 0.f, TEXT("jump_to_the_start"));
}

void UWorldBuilderEditorTestSubsystem::StepRoomWholeScreen()
{
	M_Widget->GetCuttingRoom()->PlayFullScreen();
}

void UWorldBuilderEditorTestSubsystem::StepRoomCloses()
{
	using namespace WorldBuilderEditorCuttingRoomStepsPrivate;
	Check(not IsValid(M_Widget->GetCuttingRoom()) && GetHasWholeScreen(*GetWorld()), TEXT("another_tool_closes_the_cutting_room"));
	M_Editor->GetSettings().Tool = EWorldBuilderTool::Intro;
	M_Editor->ApplySettings();
}

#endif
