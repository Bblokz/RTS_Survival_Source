// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderFilmList.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderHistory.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderMissionEditor.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderSoundImports.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderFilms.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderMatchFilm.h"
#include "RTS_Survival/WorldBuilder/Sounds/WorldBuilderSampleWave.h"
#include "RTS_Survival/WorldBuilder/Sounds/WorldBuilderSoundCodec.h"
#include "RTS_Survival/WorldBuilder/Sounds/WorldBuilderSoundEdit.h"
#include "Serialization/MemoryWriter.h"

namespace WorldBuilderAttack29SoundsPrivate
{
	using namespace WorldBuilderOwnSoundLimits;
	using ETrack = EWorldBuilderFilmTrack;

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr int32 Intro = WorldBuilderFilmList::Intro;
	constexpr int32 TonePeriod = SampleRate / 400;
	constexpr int16 ToneLevel = 9000;
	constexpr int32 ShortToneFrames = SampleRate / 2;
	constexpr int32 MusicFrames = 4 * SampleRate;
	constexpr int32 QuietFrames = SampleRate / 2;
	constexpr float FirstMusicStart = 0.f;
	constexpr float SecondMusicStart = 2.f;
	constexpr double WaitSeconds = 0.6;
	constexpr float PollSeconds = 0.001f;
	constexpr float GainTolerance = 0.001f;

	struct FBench
	{
		FBench()
			: Map(FWorldBuilderDocument::MakeNew(TEXT("Sound and film edits"), TEXT("Test"), WorldBuilderLimits::SmallMapComponents))
		{
			const UWorldBuilderCatalog& Catalog = *NewObject<UWorldBuilderCatalog>(GetTransientPackage());
			Editor.Begin(*Map, Catalog, [this](FWorldBuilderEdit&& Edit) { History.Add(MoveTemp(Edit)); });
			Editor.GetFilms().SetHasMagnet(false);
			Imports.SetDocument(*Map);
		}

		bool Undo()
		{
			const FWorldBuilderEdit* const Edit = History.Undo(*Map, Map->Terrain);
			Editor.CheckSelection(Edit ? Edit->MissionAfter.GetPtrOrNull() : nullptr);
			return Edit != nullptr;
		}

		const TSharedRef<FWorldBuilderDocument> Map;
		FWorldBuilderHistory History;
		FWorldBuilderMissionEditor Editor;
		FWorldBuilderSoundImports Imports;
	};

	struct FWaveFiles
	{
		FWaveFiles()
			: Folder(FPaths::ProjectSavedDir() / TEXT("WorldBuilder") / (TEXT("Attack29Sounds_") + FGuid::NewGuid().ToString()))
			, Original(Folder / TEXT("original.wav"))
			, Copy(Folder / TEXT("copy.wav"))
		{
		}

		~FWaveFiles()
		{
			IFileManager::Get().Delete(*Original, false);
			IFileManager::Get().Delete(*Copy, false);
			IFileManager::Get().DeleteDirectory(*Folder, false, false);
		}

		bool Write(const FString& Path, FWorldBuilderSamples Samples) const
		{
			constexpr uint32 FourCCBytes = 4;
			constexpr uint32 ChunkOverhead = FourCCBytes + sizeof(uint32);
			constexpr uint32 PcmFormatBytes = 16;
			constexpr uint16 PcmFormat = 1;
			constexpr uint16 BitsPerByte = 8;
			uint32 FormatBytes = PcmFormatBytes;
			uint32 DataBytes = Samples.Samples.Num() * sizeof(int16);
			uint32 RiffBytes = FourCCBytes + ChunkOverhead + FormatBytes + ChunkOverhead + DataBytes;
			uint16 Codec = PcmFormat;
			uint16 Channels = static_cast<uint16>(Samples.Channels);
			uint16 FrameBytes = Channels * sizeof(int16);
			uint16 Bits = sizeof(int16) * BitsPerByte;
			uint32 Rate = SampleRate;
			uint32 ByteRate = Rate * FrameBytes;
			ANSICHAR Riff[] = "RIFF";
			ANSICHAR Format[] = "WAVEfmt ";
			ANSICHAR Data[] = "data";
			TArray<uint8> Bytes;
			FMemoryWriter Writer(Bytes);
			Writer.Serialize(Riff, FourCCBytes);
			Writer << RiffBytes;
			Writer.Serialize(Format, sizeof(Format) - 1);
			Writer << FormatBytes << Codec << Channels << Rate << ByteRate << FrameBytes << Bits;
			Writer.Serialize(Data, FourCCBytes);
			Writer << DataBytes;
			Writer.Serialize(Samples.Samples.GetData(), DataBytes);
			return IFileManager::Get().MakeDirectory(*Folder, true) && FFileHelper::SaveArrayToFile(Bytes, *Path);
		}

		const FString Folder;
		const FString Original;
		const FString Copy;
	};

	FWorldBuilderSamples MakeTone(const int32 Frames, const int32 Period = TonePeriod, const int32 Padding = 0,
	                              const int32 Channels = 1)
	{
		FWorldBuilderSamples Samples;
		Samples.Channels = Channels;
		Samples.Samples.SetNumZeroed((Frames + Padding + Padding) * Channels);
		for (int32 Frame = 0; Frame < Frames; ++Frame)
		{
			const double Phase = UE_TWO_PI * (Frame % Period) / Period;
			Samples.Samples[(Padding + Frame) * Channels] = static_cast<int16>(FMath::RoundToInt(FMath::Sin(Phase) * ToneLevel));
		}
		return Samples;
	}

	FWorldBuilderOwnSound Pack(const TCHAR* const Name, const ETrack Track, const FWorldBuilderSamples& Samples)
	{
		FWorldBuilderOwnSound Sound;
		Sound.Name = Name;
		Sound.Track = Track;
		Sound.Data = WorldBuilderSoundCodec::Pack(Samples, Track);
		if (Sound.Data)
		{
			Sound.Id = WorldBuilderOwnSounds::MakeId(*Sound.Data);
		}
		return Sound;
	}

	bool WaitFor(const TFunctionRef<bool()> Check)
	{
		const double Deadline = FPlatformTime::Seconds() + WaitSeconds;
		do
		{
			if (Check())
			{
				return true;
			}
			FPlatformProcess::SleepNoStats(PollSeconds);
		}
		while (FPlatformTime::Seconds() < Deadline);
		return false;
	}

	bool FinishImports(FBench& Bench)
	{
		return WaitFor([&Bench]
		{
			Bench.Imports.Update(*Bench.Map, Bench.Editor);
			return not Bench.Imports.GetIsImporting();
		});
	}

	bool WaitUntilReady(FWorldBuilderSoundChange& Change)
	{
		return WaitFor([&Change]
		{
			Change.Update();
			return Change.GetIsReady();
		});
	}

	bool DropSound(FBench& Bench, const FWorldBuilderOwnSound& Sound, const float Seconds)
	{
		FText Error;
		return Bench.Editor.GetFilms().AddOwnSounds({Sound}, Seconds, Error) == 1 && Error.IsEmpty();
	}

	float GetGainOfSound(const TArray<FWorldBuilderFilmClip>& Clips, const FString& Id, const float Seconds)
	{
		const int32 Index = Clips.IndexOfByPredicate([&Id, Seconds](const FWorldBuilderFilmClip& Clip)
		{
			return Clip.SoundId.Equals(Id, ESearchCase::CaseSensitive) && Clip.Start <= Seconds && Seconds < Clip.GetEnd();
		});
		return WorldBuilderFilmClips::GetLoudness(Clips, Index, Seconds);
	}

	bool HasCenteredAudio(UWorldBuilderSampleWave& Preview)
	{
		const int32 Channels = Preview.NumChannels;
		if (Channels <= 0 || Channels > MaxChannels)
		{
			return false;
		}
		const int32 Count = PacketSamples * Channels;
		TArray<uint8> Bytes;
		if (Preview.OnGeneratePCMAudio(Bytes, Count) != Count || Bytes.Num() != Count * static_cast<int32>(sizeof(int16)))
		{
			return false;
		}
		const int16* const Pcm = reinterpret_cast<const int16*>(Bytes.GetData());
		bool bHasAudio = false;
		for (int32 Sample = 0; Sample < Count; Sample += Channels)
		{
			if (Pcm[Sample] != Pcm[Sample + Channels - 1])
			{
				return false;
			}
			bHasAudio |= Pcm[Sample] != 0;
		}
		return bHasAudio;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack29SoundsReimportFindsAnUnchangedSourceTest,
	"RTS.WorldBuilder.Attack29.SoundsReimportFindsAnUnchangedSource", WorldBuilderAttack29SoundsPrivate::Flags)

bool FWorldBuilderAttack29SoundsReimportFindsAnUnchangedSourceTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack29SoundsPrivate;
	const FWaveFiles Files;
	const FWorldBuilderSamples Original = MakeTone(ShortToneFrames, TonePeriod, QuietFrames);
	if (not TestTrue(TEXT("The original recording and a copy include trimmable silence"),
		Files.Write(Files.Original, Original) && Files.Write(Files.Copy, Original)))
	{
		return false;
	}
	FBench Bench;
	const TArray<FWorldBuilderOwnSound>& Sounds = Bench.Map->Mission.OwnSounds;
	if (not TestTrue(TEXT("The original file imports with its silence trimmed"),
		Bench.Imports.Add({Files.Original}, ETrack::Sound, {}, Intro).IsEmpty() && FinishImports(Bench) && Sounds.Num() == 1
		&& Sounds[0].Data && Sounds[0].Data->SampleCount < Original.GetFrames()))
	{
		return false;
	}
	if (not TestTrue(TEXT("The first path now holds a different take and the unchanged copy reimports"),
		Files.Write(Files.Original, MakeTone(ShortToneFrames, TonePeriod / 2, QuietFrames))
		&& Bench.Imports.Add({Files.Copy}, ETrack::Sound, {}, Intro).IsEmpty() && FinishImports(Bench) && Sounds.Num() == 1))
	{
		return false;
	}
	FWorldBuilderSoundChange Change;
	Change.Begin(Sounds[0], Bench.Imports.FindOrigin(Sounds[0].Id));
	if (not TestTrue(TEXT("The imported sound can open in the trim window"), WaitUntilReady(Change)))
	{
		return false;
	}
	TestTrue(TEXT("After reimporting a good copy the window can recover the original trimmed-off audio"),
		Change.GetHasFile() && Change.GetSamples()->GetFrames() == Original.GetFrames());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack29SoundsShorterRecordingClampsPlayheadTest,
	"RTS.WorldBuilder.Attack29.SoundsShorterRecordingClampsPlayhead", WorldBuilderAttack29SoundsPrivate::Flags)

bool FWorldBuilderAttack29SoundsShorterRecordingClampsPlayheadTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack29SoundsPrivate;
	constexpr float PieceStart = 1.f;
	constexpr int32 TrimEnd = SampleRate;
	const FWorldBuilderSamples Recording = MakeTone(MusicFrames);
	const FWorldBuilderOwnSound Original = Pack(TEXT("Whistle"), ETrack::Sound, Recording);
	const FWorldBuilderOwnSound Short = Pack(TEXT("Whistle"), ETrack::Sound, WorldBuilderSoundEdit::Cut(Recording, {0, TrimEnd}));
	FBench Bench;
	FWorldBuilderFilmEditor& Film = Bench.Editor.GetFilms();
	if (not TestTrue(TEXT("A draft film can have a recording before shots are added"), DropSound(Bench, Original, PieceStart)))
	{
		return false;
	}
	const float OldEnd = PieceStart + Original.GetSeconds();
	Film.SetPlayhead(OldEnd);
	FText Error;
	if (not TestTrue(TEXT("The window can shorten the end of the last piece"), Film.GetPlayhead() == OldEnd
		&& Film.ReplaceOwnSound(Original.Id, Short, 0.f, Error) && Error.IsEmpty() && Film.GetClip()))
	{
		return false;
	}
	const float NewEnd = PieceStart + Short.GetSeconds();
	TestEqual(TEXT("The selected whole piece now ends at the shorter recording's end"), Film.GetClip()->GetEnd(), NewEnd);
	TestEqual(TEXT("Applying the trim keeps the playhead within the timeline at the new last edge"), Film.GetPlayhead(), NewEnd);
	TestTrue(TEXT("Undo restores both the recording and the old timeline edge"), Bench.Undo()
		&& Bench.Map->Mission.FilmClips.Num() == 1 && Bench.Map->Mission.FilmClips[0].GetEnd() == OldEnd
		&& WorldBuilderOwnSounds::Find(Bench.Map->Mission.OwnSounds, Original.Id));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack29SoundsMutedMusicDoesNotDampenOtherPieceTest,
	"RTS.WorldBuilder.Attack29.SoundsMutedMusicDoesNotDampenOtherPiece", WorldBuilderAttack29SoundsPrivate::Flags)

bool FWorldBuilderAttack29SoundsMutedMusicDoesNotDampenOtherPieceTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack29SoundsPrivate;
	constexpr float ListenAt = 3.f;
	const FWorldBuilderOwnSound First = Pack(TEXT("Radio"), ETrack::Music, MakeTone(MusicFrames));
	const FWorldBuilderOwnSound Second = Pack(TEXT("Jingle"), ETrack::Music, MakeTone(MusicFrames, TonePeriod / 2));
	FBench Bench;
	FWorldBuilderFilmEditor& Film = Bench.Editor.GetFilms();
	if (not TestTrue(TEXT("The first recording plays under the camera shot"), Film.AddShot({}) && DropSound(Bench, First, FirstMusicStart)))
	{
		return false;
	}
	const TArray<FWorldBuilderFilmClip>& Clips = Bench.Map->Mission.FilmClips;
	const float FirstAlone = GetGainOfSound(Clips, First.Id, ListenAt);
	if (not TestTrue(TEXT("A second recording overlaps the audible first one"), FirstAlone > 0.f && DropSound(Bench, Second, SecondMusicStart)))
	{
		return false;
	}
	Film.EditClip(FText::FromString(TEXT("Volume")), [](FWorldBuilderFilmClip& Clip) { Clip.Volume = 0.f; });
	TestEqual(TEXT("The muted piece has no output"), GetGainOfSound(Clips, Second.Id, ListenAt), 0.f);
	TestEqual(TEXT("A muted music piece leaves the original recording as audible as it was alone"),
		GetGainOfSound(Clips, First.Id, ListenAt), FirstAlone, GainTolerance);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack29SoundsBladePreservesAutomaticMusicCrossfadeTest,
	"RTS.WorldBuilder.Attack29.SoundsBladePreservesAutomaticMusicCrossfade", WorldBuilderAttack29SoundsPrivate::Flags)

bool FWorldBuilderAttack29SoundsBladePreservesAutomaticMusicCrossfadeTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack29SoundsPrivate;
	constexpr float CutAt = 3.f;
	constexpr float BeforeCut = 2.5f;
	constexpr float AfterCut = 3.25f;
	const FWorldBuilderOwnSound First = Pack(TEXT("Radio"), ETrack::Music, MakeTone(MusicFrames));
	const FWorldBuilderOwnSound Second = Pack(TEXT("Jingle"), ETrack::Music, MakeTone(MusicFrames, TonePeriod / 2));
	FBench Bench;
	FWorldBuilderFilmEditor& Film = Bench.Editor.GetFilms();
	if (not TestTrue(TEXT("Two recordings crossfade during the intro"), Film.AddShot({}) && DropSound(Bench, First, FirstMusicStart)
		&& DropSound(Bench, Second, SecondMusicStart)))
	{
		return false;
	}
	const TArray<FWorldBuilderFilmClip>& Clips = Bench.Map->Mission.FilmClips;
	const float Before = GetGainOfSound(Clips, First.Id, BeforeCut);
	const float After = GetGainOfSound(Clips, First.Id, AfterCut);
	const FWorldBuilderFilmItem Outgoing(EWorldBuilderFilmItem::Clip, 0);
	if (not TestTrue(TEXT("The blade divides the outgoing recording in the overlap"), Before > After && After > 0.f
		&& Film.Split(Outgoing, CutAt)))
	{
		return false;
	}
	FText Error;
	const TSharedPtr<FWorldBuilderDocument> Reopened = FWorldBuilderDocument::FromBytes(Bench.Map->ToBytes(), Error);
	if (not TestTrue(TEXT("All three music pieces are in the reopened map"), Reopened.IsValid() && Reopened->Mission.FilmClips.Num() == 3))
	{
		return false;
	}
	const FWorldBuilderFilm Match = FWorldBuilderMatchFilm::MakeFlight(Reopened->Mission, Intro, [](const FVector2D&) { return 0.0; });
	TestEqual(TEXT("The outgoing recording fades at the same rate before the cut"),
		GetGainOfSound(Match.Clips, First.Id, BeforeCut), Before, GainTolerance);
	TestEqual(TEXT("The second half continues that fade instead of restarting it"),
		GetGainOfSound(Match.Clips, First.Id, AfterCut), After, GainTolerance);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack29SoundsVoicePreviewMatchesPackedChannelLayoutTest,
	"RTS.WorldBuilder.Attack29.SoundsVoicePreviewMatchesPackedChannelLayout", WorldBuilderAttack29SoundsPrivate::Flags)

bool FWorldBuilderAttack29SoundsVoicePreviewMatchesPackedChannelLayoutTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack29SoundsPrivate;
	constexpr int32 Stereo = 2;
	constexpr int32 Mono = 1;
	constexpr int32 FirstFrame = PacketSamples;
	const FWorldBuilderOwnSound Original = Pack(TEXT("Radio"), ETrack::Sound, MakeTone(ShortToneFrames, TonePeriod, 0, Stereo));
	FWorldBuilderSoundChange Change;
	Change.Begin(Original, {});
	if (not TestTrue(TEXT("The window opens the stereo recording stored in the map"),
		WaitUntilReady(Change) && Change.GetSamples()->Channels == Stereo))
	{
		return false;
	}
	Change.Change([](FWorldBuilderImportSettings& Settings) { Settings.Track = ETrack::Voice; });
	Change.Change([](FWorldBuilderImportSettings& Settings) { Settings.Range.Start = FirstFrame; });
	UWorldBuilderSampleWave* const Preview = UWorldBuilderSampleWave::Make(GetTransientPackage(), Change.GetSamples(),
		Change.GetSettings(), Change.GetGain(), FirstFrame, true);
	if (not TestNotNull(TEXT("The cut can be previewed as a voice before accepting"), Preview))
	{
		return false;
	}
	Change.Finish();
	if (not TestTrue(TEXT("Accepting the edit finishes packing the new voice"), WaitFor([&Change]
	{
		Change.Update();
		return not Change.GetIsPacking();
	})))
	{
		return false;
	}
	const TOptional<FWorldBuilderOwnSound> Result = Change.TakeResult();
	if (not TestTrue(TEXT("The accepted voice is packed in mono"), Result.IsSet() && Result->Data && Result->Data->Channels == Mono))
	{
		return false;
	}
	TestTrue(TEXT("The trim-window preview sounds centered like the accepted voice"), HasCenteredAudio(*Preview));
	return true;
}

#endif
