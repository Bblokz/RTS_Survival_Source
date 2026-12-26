// Copyright (C) Bas Blokzijl - All rights reserved.

// Steps of the automatic builder test for sounds that players import: sound files that the test makes itself go into the list and onto
// the timeline, one of them is trimmed in its window, and a broken one stays out. The play test finds them in the match.

#include "WorldBuilderEditorTestSubsystem.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderEditor.h"
#include "RTS_Survival/WorldBuilder/UI/W_WorldBuilder.h"
#include "RTS_Survival/WorldBuilder/UI/W_WorldBuilderCuttingRoom.h"
#include "RTS_Survival/WorldBuilder/UI/W_WorldBuilderSoundWindow.h"
#include "Widgets/SWindow.h"
#include "WorldBuilderEditorTestPlaces.h"
#include "WorldBuilderTestChecks.h"

namespace WorldBuilderEditorOwnSoundStepsPrivate
{
	constexpr int32 Rate = 44100;
	constexpr float Loud = 0.5f;
	constexpr float DropAt = 4.f;
	constexpr float CutSeconds = 0.5f;
	constexpr int32 FirstSounds = 3;
	const TCHAR* const VoiceFile = TEXT("Commander briefing.wav");
	const TCHAR* const MusicFile = TEXT("03 - night_march.wav");
	const TCHAR* const NoiseFile = TEXT("Bridge collapses.wav");
	const TCHAR* const OrderFile = TEXT("Retreat, all units.wav");
	const TCHAR* const BrokenFile = TEXT("Not a sound.mp3");

	FString GetFolder()
	{
		return FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("WorldBuilder/TestSounds"));
	}

	FString GetPath(const TCHAR* const Name)
	{
		return GetFolder() / Name;
	}

	/** Writes a plain wav file with one channel. @param Wave Gives -1 to 1 for a time in seconds. */
	bool WriteWav(const TCHAR* const Name, const float Seconds, const TFunctionRef<float(float)> Wave)
	{
		const int32 Count = FMath::RoundToInt32(Seconds * Rate);
		TArray<uint8> File;
		const auto AddWords = [&File](const ANSICHAR* const Letters) { File.Append(reinterpret_cast<const uint8*>(Letters), 4); };
		const auto Add32 = [&File](const int32 Value) { File.Append(reinterpret_cast<const uint8*>(&Value), sizeof(Value)); };
		const auto Add16 = [&File](const int16 Value) { File.Append(reinterpret_cast<const uint8*>(&Value), sizeof(Value)); };
		constexpr int32 HeadBytes = 36;
		constexpr int32 FormatBytes = 16;
		constexpr int32 SampleBytes = sizeof(int16);
		AddWords("RIFF");
		Add32(HeadBytes + Count * SampleBytes);
		AddWords("WAVE");
		AddWords("fmt ");
		Add32(FormatBytes);
		Add16(1);
		Add16(1);
		Add32(Rate);
		Add32(Rate * SampleBytes);
		Add16(SampleBytes);
		Add16(SampleBytes * 8);
		AddWords("data");
		Add32(Count * SampleBytes);
		for (int32 Index = 0; Index < Count; ++Index)
		{
			const float Value = Wave(static_cast<float>(Index) / Rate);
			Add16(static_cast<int16>(FMath::Clamp(Value, -1.f, 1.f) * MAX_int16));
		}
		return FFileHelper::SaveArrayToFile(File, *GetPath(Name));
	}

	float Tone(const float Time, const float Pitch)
	{
		return FMath::Sin(UE_TWO_PI * FMath::Fmod(Time * Pitch, 1.f));
	}

	/** Words with silence between them, and before and after all of it. */
	float Speak(const float Time, const float From, const float To)
	{
		constexpr float WordSeconds = 0.55f;
		constexpr float SpokenPart = 0.65f;
		constexpr float LowVoice = 140.f;
		const float InWord = FMath::Frac((Time - From) / WordSeconds) / SpokenPart;
		if (Time < From || Time > To || InWord > 1.f)
		{
			return 0.f;
		}
		const float Shape = FMath::Sin(UE_PI * InWord);
		return Loud * Shape * (Tone(Time, LowVoice) + Tone(Time, LowVoice * 3.f) * Loud) * Loud;
	}

	float Play(const float Time)
	{
		constexpr float Pitches[] = {220.f, 261.6f, 329.6f, 196.f};
		constexpr float NoteSeconds = 0.5f;
		const float Pitch = Pitches[FMath::FloorToInt32(Time / NoteSeconds) % UE_ARRAY_COUNT(Pitches)];
		return Loud * Loud * (Tone(Time, Pitch) + Tone(Time, Pitch * 1.5f) + Loud * Tone(Time, Pitch * 0.5f));
	}

	bool MakeFiles()
	{
		const FRandomStream Random(7);
		bool bAreMade = WriteWav(VoiceFile, 9.f, [](const float Time) { return Speak(Time, 1.f, 8.f); });
		bAreMade &= WriteWav(MusicFile, 50.f, [](const float Time) { return Play(Time); });
		bAreMade &= WriteWav(NoiseFile, 3.f, [&Random](const float Time) { return Random.FRandRange(-1.f, 1.f) * FMath::Exp(-Time * 2.f); });
		bAreMade &= WriteWav(OrderFile, 3.f, [](const float Time) { return Speak(Time, 0.3f, 2.7f); });
		return bAreMade && FFileHelper::SaveStringToFile(TEXT("These are only words."), *GetPath(BrokenFile));
	}

	const FWorldBuilderOwnSound* FindByName(const FWorldBuilderMission& Mission, const TCHAR* const Name)
	{
		return Mission.OwnSounds.FindByPredicate([Name](const FWorldBuilderOwnSound& Sound) { return Sound.Name.Equals(Name); });
	}

	/** @return A place on the screen, as parts of the window. */
	TOptional<FVector2D> FindOnScreen(const FVector2D& Part)
	{
		UGameViewportClient* const Viewport = IsValid(GEngine) ? GEngine->GameViewport.Get() : nullptr;
		const TSharedPtr<SWindow> Window = IsValid(Viewport) ? Viewport->GetWindow() : nullptr;
		if (not Window)
		{
			return {};
		}
		const FSlateRect Screen = Window->GetClientRectInScreen();
		return FVector2D(Screen.Left + (Screen.Right - Screen.Left) * Part.X, Screen.Top + (Screen.Bottom - Screen.Top) * Part.Y);
	}
}

void UWorldBuilderEditorTestSubsystem::AddOwnSoundSteps()
{
	constexpr bool bPicture = true;
	const auto GetHasImported = [this]
	{
		return not M_Widget->GetCuttingRoom()->GetIsImporting();
	};
	const auto GetIsWindowReady = [this]
	{
		UW_WorldBuilderSoundWindow* const Window = M_Widget->GetCuttingRoom()->GetSoundWindow();
		return IsValid(Window) && Window->GetChange().GetIsReady();
	};
	const auto GetIsWindowGone = [this]
	{
		return not IsValid(M_Widget->GetCuttingRoom()->GetSoundWindow());
	};
	M_Steps.Add({TEXT("own_sounds_import"), [this] { StepImportSounds(); }, false, GetHasImported});
	M_Steps.Add({TEXT("15f6_own_sounds"), [this] { StepOwnSounds(); }, bPicture});
	AddListenSteps();
	M_Steps.Add({TEXT("15f6a_files_over_timeline"), [this] { StepHoverFiles(); }, bPicture});
	M_Steps.Add({TEXT("own_sound_drops"), [this] { StepDropOnTimeline(); }, false, GetHasImported});
	M_Steps.Add({TEXT("15f6b_dropped"), [this] { StepDropped(); }, bPicture});
	M_Steps.Add({TEXT("15f6c_sound_window"), [this] { StepSoundWindow(); }, bPicture, GetIsWindowReady});
	M_Steps.Add({TEXT("own_sound_trims"), [this] { StepTrimSound(); }, false, GetIsWindowGone});
	M_Steps.Add({TEXT("own_sound_trimmed"), [this] { StepTrimmed(); }, false});
	M_Steps.Add({TEXT("own_sound_film_spam"), [this] { StepSpamPlay(); }, false});
	M_Steps.Add({TEXT("own_sound_film_stops"), [this]
	{
		CheckOwnSoundsHeard(1, TEXT("spamming_play_does_not_stack"));
		M_Widget->GetCuttingRoom()->PressSpace();
		M_Widget->GetCuttingRoom()->TickFilm(0.f);
	}, false});
	M_Steps.Add({TEXT("own_sound_film_quiet"), [this] { CheckOwnSoundsHeard(0, TEXT("stopped_film_is_silent")); }, false});
	M_Steps.Add({TEXT("own_sound_broken"), [this] { StepBrokenSound(); }, false, GetHasImported});
	M_Steps.Add({TEXT("15f6d_broken_sound"), [this] { StepBrokenSoundLeft(); }, bPicture});
	M_Steps.Add({TEXT("own_sounds_done"), [this]
	{
		M_Widget->GetCuttingRoom()->ShowTrack({});
		M_Editor->GetMission().GetFilms().ClearSelection();
	}, false});
}

void UWorldBuilderEditorTestSubsystem::AddListenSteps()
{
	M_Steps.Add({TEXT("own_sound_listen"), [this] { StepListen(); }, false});
	M_Steps.Add({TEXT("own_sound_listen_space"), [this]
	{
		CheckOwnSoundsHeard(1, TEXT("listening_is_heard"));
		UW_WorldBuilderCuttingRoom& Room = *M_Widget->GetCuttingRoom();
		if (not Room.GetIsListening())
		{
			// Without a mixer nothing is heard, and Space would play the film.
			return;
		}
		Room.PressSpace();
		Check(not Room.GetIsPlaying() && not Room.GetIsListening(), TEXT("space_only_stops_listening"));
	}, false});
	M_Steps.Add({TEXT("own_sound_listen_again"), [this]
	{
		CheckOwnSoundsHeard(0, TEXT("space_silences_listening"));
		StepListen();
	}, false});
	M_Steps.Add({TEXT("own_sound_listen_tab"), [this]
	{
		CheckOwnSoundsHeard(1, TEXT("listening_starts_again"));
		M_Widget->GetCuttingRoom()->ShowTrack(EWorldBuilderFilmTrack::Title);
	}, false});
	M_Steps.Add({TEXT("own_sound_listen_escape"), [this]
	{
		CheckOwnSoundsHeard(0, TEXT("another_tab_silences_listening"));
		M_Widget->GetCuttingRoom()->ShowMine();
		StepListen();
		M_Widget->GetCuttingRoom()->HandleEscape();
	}, false});
	M_Steps.Add({TEXT("own_sound_listen_quiet"), [this] { CheckOwnSoundsHeard(0, TEXT("escape_silences_listening")); }, false});
}

void UWorldBuilderEditorTestSubsystem::CheckOwnSoundsHeard(const int32 Count, const TCHAR* const What)
{
	constexpr bool bOnlyOwn = true;
	const TOptional<int32> Heard = WorldBuilderTestChecks::CountSoundsInMixer(*M_Editor->GetWorld(), bOnlyOwn);
	Check(not Heard.IsSet() || *Heard == Count, What, FString::FromInt(Heard.Get(INDEX_NONE)));
}

void UWorldBuilderEditorTestSubsystem::StepListen()
{
	const FWorldBuilderOwnSound* const Music =
		WorldBuilderEditorOwnSoundStepsPrivate::FindByName(M_Editor->GetDocument()->Mission, TEXT("Night march"));
	const bool bIsHeard = Music && M_Widget->GetCuttingRoom()->ListenToSound(Music->Id);
	Check(bIsHeard || not M_Editor->GetWorld()->GetAudioDeviceRaw(), TEXT("list_plays_a_sound"));
}

void UWorldBuilderEditorTestSubsystem::StepSpamPlay()
{
	constexpr float InsidePiece = WorldBuilderEditorOwnSoundStepsPrivate::DropAt + 0.2f;
	constexpr float Frame = 0.01f;
	// An odd number: the film plays after the last one.
	constexpr int32 Presses = 9;
	UW_WorldBuilderCuttingRoom& Room = *M_Widget->GetCuttingRoom();
	M_Editor->GetMission().GetFilms().SetPlayhead(InsidePiece);
	for (int32 Press = 0; Press < Presses; ++Press)
	{
		Room.PressSpace();
		Room.TickFilm(Frame);
	}
	Check(Room.GetIsPlaying(), TEXT("film_plays_after_spamming"));
}

void UWorldBuilderEditorTestSubsystem::StepImportSounds()
{
	using namespace WorldBuilderEditorOwnSoundStepsPrivate;
	Check(MakeFiles(), TEXT("make_sound_files"));
	UW_WorldBuilderCuttingRoom& Room = *M_Widget->GetCuttingRoom();
	Room.SearchLibrary(FString());
	Room.ImportFiles({GetPath(VoiceFile), GetPath(MusicFile), GetPath(NoiseFile)}, {}, {});
	Check(Room.GetIsImporting(), TEXT("import_begins"));
}

void UWorldBuilderEditorTestSubsystem::StepOwnSounds()
{
	using namespace WorldBuilderEditorOwnSoundStepsPrivate;
	const FWorldBuilderMission& Now = M_Editor->GetDocument()->Mission;
	Check(Now.OwnSounds.Num() == FirstSounds, TEXT("sounds_are_in_the_map"), FString::FromInt(Now.OwnSounds.Num()));
	const FWorldBuilderOwnSound* const Voice = FindByName(Now, TEXT("Commander briefing"));
	const FWorldBuilderOwnSound* const Music = FindByName(Now, TEXT("Night march"));
	Check(Voice && Voice->Track == EWorldBuilderFilmTrack::Voice, TEXT("voice_is_a_voice"));
	Check(Voice && Voice->GetSeconds() < 8.f && Voice->GetSeconds() > 6.f, TEXT("silence_is_cut_off"),
	      FString::SanitizeFloat(Voice ? Voice->GetSeconds() : 0.f));
	Check(Music && Music->Track == EWorldBuilderFilmTrack::Music, TEXT("music_is_music"));
	Check(M_Widget->GetCuttingRoom()->SelectOwnSound(Music ? Music->Id : FString()), TEXT("own_sound_is_chosen"));
}

void UWorldBuilderEditorTestSubsystem::StepHoverFiles()
{
	using namespace WorldBuilderEditorOwnSoundStepsPrivate;
	// The row of the music, right of the middle.
	const TOptional<FVector2D> Place = FindOnScreen(FVector2D(0.55, 0.823));
	if (not FApp::CanEverRender() || not Place)
	{
		return;
	}
	Check(M_Widget->GetCuttingRoom()->HoverFiles({GetPath(OrderFile)}, *Place), TEXT("timeline_takes_files"));
}

void UWorldBuilderEditorTestSubsystem::StepDropOnTimeline()
{
	using namespace WorldBuilderEditorOwnSoundStepsPrivate;
	UW_WorldBuilderCuttingRoom& Room = *M_Widget->GetCuttingRoom();
	Room.LeaveFiles();
	Room.ImportFiles({GetPath(OrderFile)}, DropAt, EWorldBuilderFilmTrack::Voice);
}

void UWorldBuilderEditorTestSubsystem::StepDropped()
{
	using namespace WorldBuilderEditorOwnSoundStepsPrivate;
	const FWorldBuilderMission& Now = M_Editor->GetDocument()->Mission;
	const FWorldBuilderMission After = Now;
	const FWorldBuilderOwnSound* const Order = FindByName(Now, TEXT("Retreat, all units"));
	Check(Order != nullptr && Now.OwnSounds.Num() == FirstSounds + 1, TEXT("dropped_file_is_in_the_map"));
	Check(Order && WorldBuilderOwnSounds::CountUses(Now, Order->Id) == 1, TEXT("dropped_file_has_its_piece"));
	const int32 Pieces = Now.FilmClips.Num();
	M_Editor->Undo();
	Check(Now.OwnSounds.Num() == FirstSounds && Now.FilmClips.Num() == Pieces - 1, TEXT("one_undo_for_sound_and_piece"));
	M_Editor->Redo();
	Check(Now == After, TEXT("redo_sound_and_piece"));
}

void UWorldBuilderEditorTestSubsystem::StepSoundWindow()
{
	using namespace WorldBuilderEditorOwnSoundStepsPrivate;
	const FWorldBuilderOwnSound* const Order = FindByName(M_Editor->GetDocument()->Mission, TEXT("Retreat, all units"));
	Check(Order && M_Widget->GetCuttingRoom()->OpenSoundWindow(Order->Id), TEXT("sound_window_opens"));
}

void UWorldBuilderEditorTestSubsystem::StepTrimSound()
{
	using namespace WorldBuilderEditorOwnSoundStepsPrivate;
	UW_WorldBuilderSoundWindow* const Window = M_Widget->GetCuttingRoom()->GetSoundWindow();
	if (not IsValid(Window))
	{
		return;
	}
	Check(Window->GetChange().GetHasFile(), TEXT("window_still_knows_the_file"));
	Window->GetChange().Change([](FWorldBuilderImportSettings& Settings)
	{
		Settings.Range.Start += FMath::RoundToInt32(CutSeconds * WorldBuilderOwnSoundLimits::SampleRate);
	});
	Window->Accept();
}

void UWorldBuilderEditorTestSubsystem::StepTrimmed()
{
	using namespace WorldBuilderEditorOwnSoundStepsPrivate;
	const FWorldBuilderMission& Now = M_Editor->GetDocument()->Mission;
	const FWorldBuilderMission After = Now;
	const FWorldBuilderOwnSound* const Order = FindByName(Now, TEXT("Retreat, all units"));
	const FWorldBuilderFilmClip* const Piece = Order ? Now.FilmClips.FindByPredicate([Order](const FWorldBuilderFilmClip& Clip)
	{
		return Clip.SoundId.Equals(Order->Id);
	}) : nullptr;
	Check(Piece && FMath::IsNearlyEqual(Piece->Seconds, Order->GetSeconds(), KINDA_SMALL_NUMBER), TEXT("piece_follows_the_trimmed_sound"));
	const float Seconds = Order ? Order->GetSeconds() : 0.f;
	M_Editor->Undo();
	const FWorldBuilderOwnSound* const Before = FindByName(Now, TEXT("Retreat, all units"));
	Check(Before && FMath::IsNearlyEqual(Before->GetSeconds() - Seconds, CutSeconds, 0.01f), TEXT("trim_cuts_half_a_second"),
	      FString::SanitizeFloat(Before ? Before->GetSeconds() - Seconds : 0.f));
	M_Editor->Redo();
	Check(Now == After, TEXT("redo_trim"));
}

void UWorldBuilderEditorTestSubsystem::StepBrokenSound()
{
	using namespace WorldBuilderEditorOwnSoundStepsPrivate;
	M_Widget->GetCuttingRoom()->ImportFiles({GetPath(BrokenFile)}, {}, {});
}

void UWorldBuilderEditorTestSubsystem::StepBrokenSoundLeft()
{
	using namespace WorldBuilderEditorOwnSoundStepsPrivate;
	Check(M_Editor->GetDocument()->Mission.OwnSounds.Num() == FirstSounds + 1, TEXT("broken_file_stays_out"));
	// Only what this test wrote.
	IFileManager& Files = IFileManager::Get();
	for (const TCHAR* const Name : {VoiceFile, MusicFile, NoiseFile, OrderFile, BrokenFile})
	{
		Files.Delete(*GetPath(Name));
	}
}

#endif
